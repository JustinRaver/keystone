#include "scene.metal"

struct GBuf {
  float3 clear, alb, spec, n;
  float rough, depth, hitDist;
  float3 p, prev, chip;
  bool sky, pane, specks;
};
inline float3 matteAlbedo(Surf s) { return s.metal > 0.5f ? s.alb * 0.6f : s.alb; }
// Light that comes to a point from the sky and from other stones: one ray that ends in the stored light. Windows and
// candles are counted as lights
inline float3 bounced(thread Scene& S, float3 P, float3 gn, float3 n, float foot, thread Rng& r) {
  float3 d = cosineDir(n, rnd2(r));
  if (dot(d, gn) <= 0) return 0;
  float3 o = P;
  bool ok;
  Hit h;
  for (int k = 0; k < 3; k++) {
    h = trace(S, o, d, 1e-3f, 1e5f, MASK_SOLID | MASK_GLASS, ok);
    if (!ok) return PI * skyBehind(S, d);
    if (h.mat != 9) break;
    if (S.wins[h.seed].on > 0.5f) return 0;
    o = h.p + d * 1e-3f;
    ok = false;
  }
  if (!ok) return 0;
  Surf s = surface(S, h, foot, false);
  return matteAlbedo(s) * cacheRead(S, h.p, h.n, r).rgb;
}
// All light that falls on a point
inline float3 gather(thread Scene& S, float3 P, float3 gn, float3 n, thread Rng& r) {
  constant FrameU& U = S.U;
  float3 E = 0, tl;
  bool cd;
  float3 sd = coneDir(U.sunDir, U.sunCos, rnd2(r));
  float c = dot(n, sd);
  if (c > 0 && dot(gn, sd) > 0) E += sunThrough(S, P, sd) * c;
  return E + areaLight(S, P, n, r, 3, tl, cd) + bounced(S, P, gn, n, 0.6f, r);
}
// The noise filter gives the points around a small thing the motion of this thing, and shows a piece of another place
// there. With F_CHIPS, a chip that flies and is smaller than about three points goes around the filter:
// the path looks past it, chipLight gives it its light, and fogApply draws it into the large picture
inline bool isSpeck(thread Scene& S, uint slot, float3 p) {
  // in the fall only chips are scaled
  const device GpuDyn& D = S.dyn[slot];
  const float a = S.U.pixelAngle * distance(p, S.U.cam);
  return length(D.now[0].xyz) < min(0.9f, 3 * a) && distance((D.back * float4(p, 1)).xyz, p) > 0.3f * a;
}
inline float3 pathLight(thread Scene& S, float3 o, float3 d, thread Rng& r, thread GBuf& G) {
  constant FrameU& U = S.U;
  float3 L = 0, T = 1;
  bool first = true, soft = false;
  float travelled = 0, rough = 0;
  G.clear = 0;
  G.specks = false;
  G.chip = 0;
  G.sky = true;
  G.pane = false;
  G.alb = 0;
  G.spec = 0;
  G.n = -d;
  G.rough = 1;
  G.depth = 1e6f;
  G.hitDist = 0;
  G.p = o + d * 1e5f;
  G.prev = G.p;
  for (uint bounce = 0; bounce < 3; bounce++) {
    bool ok;
    Hit h;
    float3 oo = o;
    float seg = 0;
    for (int pass = 0, chips = 0; pass < 6; pass++) {
      // straight and glossy rays see the glass; soft rays end there, because windows already counted as lights
      h = trace(S, oo, d, pass + chips ? 2e-3f : 1e-3f, 1e5f, MASK_SOLID | MASK_GLASS | MASK_FLAME, ok);
      if (!ok) break;
      seg += h.t;
      if (first && (U.flags & F_CHIPS) && h.inst == INST_DYN && isSpeck(S, h.slot, h.p)) {
        if (!G.specks) {
          G.specks = true;
          G.chip = h.p;
        }
        oo = h.p;
        if (++chips < 24) pass--;
        continue;
      }
      if (h.mat != 9) break;
      if (S.wins[h.seed].on < 0.5f) {
        oo = h.p;
        continue;
      }
      float4 g = glassTexel(S, h.seed, h.p, bounce == 0 ? seg * U.pixelAngle : 0.06f);
      if (soft && dot(float3(S.wins[h.seed].n), d) < 0) return L;
      if (first) {
        G.sky = false;
        G.alb = clamp(g.rgb, 0.03f, 1.0f);
        G.spec = 0.04f;
        G.n = h.n;
        G.rough = 0.6f;
        G.depth = seg;
        G.p = h.p;
        G.prev = h.p;
        G.pane = dot(float3(S.wins[h.seed].n), d) < 0;
        first = false;
      }
      (bounce ? L : G.clear) += T * g.rgb * glassGlow(S, h.seed, -d) * U.glassScatter;
      if (dot(float3(S.wins[h.seed].n), d) > 0) {  // from outside: old glass mirrors the sky unevenly
        float wob = S.noise.sample(smpRepeat, h.p / 0.9f, level(1)).b - 0.5f,
              wob2 = S.noise.sample(smpRepeat, h.p / 0.7f + 0.3f, level(1)).b - 0.5f;
        float3 t, b;
        basis(h.n, t, b);
        float3 rn = normalize(h.n + (t * wob + b * wob2) * 0.35f), rd = reflect(d, rn);
        (bounce ? L : G.clear) +=
            T * (0.06f + 0.5f * pow(1 - abs(dot(d, rn)), 5.0f)) * skyBehind(S, rd) * (rd.y > 0 ? 1.0f : 0.5f);
      }
      T *= g.rgb * (1 - U.glassScatter);
      oo = h.p;
      if (max3(T.x, T.y, T.z) < 1e-5f) return L;
    }
    if (!ok) {
      (bounce || first ? L : G.clear) += T * skyBehind(S, d);
      break;
    }
    if (bounce == 0 && seg > 60 && U.fog > 0) {
      float k = 1 - exp(-(seg - 60) * U.fog);
      L += T * k * farAir(S, d) * float3(0.92f, 0.97f, 1.05f);
      T *= 1 - k;
    }
    travelled += seg;
    float foot = travelled * U.pixelAngle * (bounce ? 4.0f + 40.0f * rough : 1.0f);
    if (h.mat == 14) {
      float3 fl = float3(1.0f, 0.55f, 0.20f) * 5200 * U.candleGain;
      if (!soft && rough < 0.45f) (bounce ? L : G.clear) += T * (bounce ? min(fl, 40.0f * fl / 5200) : fl);
      if (first) {
        G.sky = false;
        G.alb = 1;
        G.n = h.n;
        G.depth = seg;
        G.p = h.p;
        G.prev = h.p;
      }
      break;
    }
    float3 P = h.p + h.n * (1.2e-3f + 2e-5f * travelled), v = -d;
    if (soft || rough > 0.42f) {  // end in the stored light; some rays renew it
      Surf s = surface(S, h, foot, false);
      float4 e = cacheRead(S, h.p, h.n, r);
      bool renew = e.w < 6 || rnd(r) < U.cacheRate;
      if (h.mat == 24) L += T * s.emit;
      if (renew) {
        float3 E = gather(S, P, h.n, s.n, r);
        if (all(E >= 0) && !any(isinf(E))) cacheWrite(S, h.p, h.n, E);
        if (e.w < 6) e.rgb = mix(E, e.rgb, e.w / 6);
      }
      L += T * matteAlbedo(s) / PI * e.rgb;
      break;
    }
    Surf s = surface(S, h, foot, bounce == 0);
    if (h.mat == 24) L += T * s.emit;
    if (dot(s.n, v) < 0.02f) s.n = normalize(s.n + v * (0.02f - dot(s.n, v)));
    float3 f0 = specF0(s);
    float nv = saturate(dot(s.n, v));
    float3 es = envApprox(f0, s.rough, nv), kd = s.alb * (1 - s.metal) * (1 - es);
    bool matte = s.rough > 0.55f && s.metal < 0.5f;
    if (matte) kd += es;
    if (first) {
      G.sky = false;
      G.alb = kd;
      G.spec = es;
      G.n = s.n;
      G.rough = s.rough;
      G.depth = travelled;
      G.p = h.p;
      G.prev = h.p;
      if (h.inst == INST_DYN) G.prev = (S.dyn[h.slot].back * float4(h.p, 1)).xyz;
      else if (h.inst) G.prev = (S.inst[h.inst].back * float4(h.p, 1)).xyz;
      first = false;
    }
    if (bounce == 2) {
      L += T * (kd + es * 0.5f) / PI * cacheRead(S, h.p, h.n, r).rgb;
      break;
    }
    float c = dot(s.n, U.sunDir);
    if (c > 0 && dot(h.n, U.sunDir) > 0) {
      float2 u = rnd2(r);
      float far = 0;
      float3 E = sunThrough(S, P, coneDir(U.sunDir, U.sunCos, u), far);
      if (!bounce) {
        // two rays from opposite sides of the sun; where they disagree lies a soft edge, and six more follow
        float3 E2 = sunThrough(S, P, coneDir(U.sunDir, U.sunCos, float2(1 - u.x, u.y + 0.5f)), far);
        const bool edge = abs(lum(E) - lum(E2)) > 0.1f * (lum(E) + lum(E2));
        E = (E + E2) / 2;
        if (edge) {
          float3 more = 0;
          for (int k = 0; k < 6; k++)
            more +=
                sunThrough(S, P, coneDir(U.sunDir, U.sunCos, float2((k + rnd(r)) / 6, u.y + 0.25f + 0.382f * k)), far);
          E = (E * 2 + more) / 8;
        }
      }
      if (lum(E) > 0) {
        // a sharp pattern goes around the noise filter, which would blur it. Behind a far window the width of the sun
        // blurs the pattern over many points, and there the filter only takes the grain away
        E = T * E * (kd * (c / PI) + min(evalSpec(s, v, U.sunDir), 40.0f));
        const float w = bounce ? 1 : smoothstep(8.0f, 24.0f, far * 0.0093f / foot);
        L += E * w;
        G.clear += E * (1 - w);
      }
    }
    const uint N = bounce ? 1 : U.lights;
    for (uint k = 0; k < N; k++) {
      float3 tl;
      bool cd;
      float3 E = areaLight(S, P, s.n, r, bounce ? 3 : 6, tl, cd) / N;
      if (lum(E) > 0) {
        L += T * E * kd / PI;
        if (cd && s.rough > 0.3f) L += T * E / max(dot(s.n, tl), 0.05f) * min(evalSpec(s, v, tl), 20.0f);
      }
    }
    // figures are small and dark: the filter has little to work with, so they get more rays
    uint K = 1;
    if (!bounce) {
      K = h.mat == 16 ? 8 : U.bounces;
      float3 E = 0;
      for (uint k = 1; k < K; k++) E += bounced(S, P, h.n, s.n, 0.6f, r);
      L += T * E * kd / (PI * K);
    }
    float ps = clamp(lum(es) / max(1e-4f, lum(es) + lum(kd)), 0.10f, 0.90f);
    if (s.metal > 0.5f) ps = 1;
    if (matte) ps = 0;
    if (rnd(r) < ps) {
      float3 t, b;
      basis(s.n, t, b);
      float a = max(0.02f, s.rough * s.rough);
      float3 vl = float3(dot(v, t), dot(v, b), dot(v, s.n)), hl = sampleVNDF(vl, a, rnd2(r)),
             m = t * hl.x + b * hl.y + s.n * hl.z, nd = reflect(d, m);
      float nl = dot(s.n, nd);
      if (nl <= 0 || dot(nd, h.n) <= 0) break;
      float a2 = a * a, g1v = 2 * nv / (nv + sqrt(a2 + (1 - a2) * nv * nv)), g2 = 2 * nl * nv * smithG(nl, nv, a) * 2;
      T *= fresnel(f0, saturate(dot(v, m))) * min(g2 / max(g1v, 1e-5f), 1.0f) / ps;
      d = nd;
      soft = false;
      rough = max(rough, s.rough);
      if (bounce == 0) {
        bool k2;
        Hit h2 = trace(S, P, d, 1e-3f, 400, MASK_SOLID, k2);
        G.hitDist = k2 ? h2.t : 400;
      }
    } else {
      d = cosineDir(s.n, rnd2(r));
      if (dot(d, h.n) <= 0) break;
      T *= kd / (1 - ps);
      T /= K;
      soft = true;
      rough = 1;
    }
    o = P;
  }
  return L;
}

// The building as if the stone were smoke: every surface along the ray gives a little light at its edges
inline float3 xrayLight(thread Scene& S, constant FrameU& U, float3 o, float3 d, thread GBuf& G) {
  float3 L = 0,
         back = mix(float3(.0105f, .0170f, .0310f), float3(.0016f, .0030f, .0070f), smoothstep(-.05f, .55f, d.y));
  float T = 1, t = 0, wsum = 0, dsum = 0;
  bool solid = false;
  G.sky = true;
  G.p = o + d * 400;
  G.prev = G.p;
  G.n = -d;
  G.alb = float3(1);
  G.spec = 0;
  G.rough = 1;
  G.hitDist = 0;
  G.pane = G.specks = false;
  G.chip = 0;
  G.depth = 1e6f;
  for (int i = 0; i < 18; i++) {
    bool ok;
    Hit h = trace(S, o, d, t + 1.2e-3f, 900, MASK_SOLID | MASK_GLASS, ok);
    if (!ok) break;
    t = h.t;
    float c = abs(dot(h.n, d)), rim = pow(1 - c, 3.0f), w = 0;
    // floors, grass, earth, houses, paving, trees, water
    const uint LAND = 1u << 3 | 1u << 4 | 1u << 10 | 1u << 11 | 1u << 12 | 1u << 13 | 1u << 18 | 1u << 19 | 1u << 20;
    bool land = (LAND >> h.mat) & 1;
    if (land) {  // the ground takes a little light from the foundations
      float2 q = h.p.xz;
      float a = length(max(abs(q - float2(-21.5f, 0)) - float2(51, 17), 0.0f)),
            b = length(max(abs(q) - float2(15, 23), 0.0f)), e = max(0.0f, length(q - float2(29.4f, 0)) - 19);
      float near = min(a, min(b, e));
      float3 ground = float3(.0085f, .0125f, .0205f) * (.35f + .65f * max(h.n.y, 0.0f)) +
                      float3(.20f, .30f, .48f) * .035f * rim +
                      float3(1.0f, .50f, .17f) * .030f * exp(-near / 7.0f) * max(h.n.y, 0.0f);
      float far = exp(-t / 420.0f);
      L += T * mix(back, ground, far);
      w = T;
      T = 0;
      solid = true;
    } else {
      float3 tint = h.mat == 9 ? float3(.10f, .28f, .52f) : float3(.17f, .32f, .56f);
      w = T * (.05f + rim);
      L += T * tint * (.0032f + .115f * rim);
      T *= .90f;
    }
    wsum += w;
    dsum += w * t;
    G.sky = false;
    if (solid || T < .06f) break;
  }
  if (!solid) L += T * back;
  if (!G.sky) {
    float m = dsum / max(wsum, 1e-5f);
    G.p = o + d * m;
    G.prev = G.p;
  }
  return L;
}
kernel void pathTrace(
    uint2 id [[thread_position_in_grid]], SCENE_ARGS, texture2d<float, access::write> oColor [[texture(3)]],
    texture2d<float, access::write> oDepth [[texture(4)]], texture2d<float, access::write> oMotion [[texture(5)]],
    texture2d<float, access::write> oAlb [[texture(6)]], texture2d<float, access::write> oSpec [[texture(7)]],
    texture2d<float, access::write> oNorm [[texture(8)]], texture2d<float, access::write> oRough [[texture(9)]],
    texture2d<float, access::write> oHit [[texture(10)]], texture2d<float, access::write> oClear [[texture(11)]],
    texture2d<float, access::write> oNear [[texture(12)]]) {
  SCENE;
  Rng r = seedRng(id, U.frame * 7919u + U.seed);
  float3 sum = 0, clear = 0;
  GBuf G0;
  const bool apart = !(U.flags & F_ACCUM);
  for (uint i = 0; i < U.spp; i++) {
    float2 j = (U.flags & F_ACCUM) ? rnd2(r) : float2(0.5f) + U.jitter;
    float2 uv = (float2(id) + j) / float2(U.w, U.h) * 2 - 1;
    float3 d = U.camZ + U.camX * uv.x - U.camY * uv.y, o = U.cam;
    if (U.lensRadius > 0) {
      float2 k = rnd2(r);
      float a = 2 * PI * k.y, q = sqrt(k.x) * U.lensRadius;
      float3 f = o + d * U.focus;
      o += (normalize(U.camX) * cos(a) + normalize(U.camY) * sin(a)) * q;
      d = f - o;
    }
    d = normalize(d);
    GBuf G;
    float3 L = 0;
    if (U.xray < 1) L = pathLight(S, o, d, r, G);
    else {
      G.clear = 0;
      G.specks = false;
    }
    if (any(isnan(L)) || any(isinf(L))) L = 0;
    if (any(isnan(G.clear)) || any(isinf(G.clear))) G.clear = 0;
    // the eye adapts to each window by itself: its colours stay deep
    if (G.pane) {
      float3 all = L + G.clear;
      float e = max3(all.x, all.y, all.z) * U.eye;
      if (e > 0.62f) {
        e = 0.62f * (1 + 0.30f * log(e / 0.62f)) / e;
        L *= e;
        G.clear *= e;
      }
    }
    float m = max3(L.x, L.y, L.z) * U.exposure, most = U.clampTo * clamp(lum(G.alb + G.spec), 0.02f, 1.0f);
    if (m > most && !G.sky && G.alb.x + G.alb.y + G.alb.z < 2.99f) L *= most / m;
    // its light is given for the finished picture, whatever the exposure
    if (U.xray > 0) {
      GBuf X;
      float3 x = xrayLight(S, U, o, d, X) / U.eye;
      L = mix(L + G.clear, x, U.xray);
      if (U.xray > 0.97f) G = X;
      G.clear = 0;
    }
    if (!apart) {
      L += G.clear;
      G.clear = 0;
    }
    sum += L;
    clear += G.clear;
    if (i == 0) G0 = G;
  }
  float3 L = sum / float(U.spp) * U.exposure;
  oColor.write(float4(L, 1), id);
  oClear.write(float4(clear / float(U.spp) * U.exposure, 0), id);
  float4 c1 = U.viewProj * float4(G0.p, 1), c0 = U.prevViewProj * float4(G0.prev, 1);
  float2 a = c1.xy / c1.w, b = c0.xy / c0.w;
  float2 mv = (b - a) * float2(0.5f, -0.5f) * float2(U.w, U.h);
  // a minus sign: a small chip
  const float z = G0.sky ? 0.0f : c1.z / c1.w;
  float4 cs = U.viewProj * float4(G0.chip, 1);
  oNear.write(float4(G0.specks ? -cs.z / cs.w : z), id);
  oDepth.write(float4(z), id);
  oMotion.write(float4(mv, 0, 0), id);
  oAlb.write(float4(G0.sky ? float3(0) : G0.alb, 1), id);
  oSpec.write(float4(G0.sky ? float3(0) : G0.spec, 1), id);
  oNorm.write(float4(G0.n, 0), id);
  oRough.write(float4(G0.rough), id);
  oHit.write(float4(G0.hitDist), id);
}

// What a small chip gets from the windows and from other stones is averaged over the pictures, for each chip. The sun
// is not: a chip flashes when it crosses a beam
kernel void chipLight(uint2 id [[thread_position_in_grid]], SCENE_ARGS, device float4* glow [[buffer(9)]],
                      texture2d<float> near [[texture(3)]], texture2d<float, access::write> out [[texture(4)]]) {
  if (near.read(id).r >= 0) return;
  SCENE;
  Rng r = seedRng(id, U.frame * 7919u + U.seed + 5);
  const float2 uv = (float2(id) + 0.5f + U.jitter) / float2(U.w, U.h) * 2 - 1;
  const float3 d = normalize(U.camZ + U.camX * uv.x - U.camY * uv.y);
  bool ok;
  Hit h = trace(S, U.cam, d, 1e-3f, 1e5f, MASK_SOLID, ok);
  if (!ok || h.inst != INST_DYN) {
    out.write(float4(0), id);
    return;
  }
  Surf s = surface(S, h, h.t * U.pixelAngle, false);
  const float3 P = h.p + h.n * 1.2e-3f;
  float3 tl;
  bool cd;
  float4 was = glow[h.slot];
  const float n = min(was.w + 1, 16.0f);
  float3 E = areaLight(S, P, s.n, r, 6, tl, cd) + bounced(S, P, h.n, s.n, 0.6f, r);
  E = all(E >= 0) && !any(isinf(E)) ? mix(was.rgb, E, 1 / n) : was.rgb;
  glow[h.slot] = float4(E, n);
  const float c = dot(s.n, U.sunDir);
  if (c > 0 && dot(h.n, U.sunDir) > 0) E += sunThrough(S, P, coneDir(U.sunDir, U.sunCos, rnd2(r))) * c;
  out.write(float4(min(matteAlbedo(s) / PI * E * U.exposure, U.clampTo), 0), id);
}

kernel void accumulate(texture2d<float> in [[texture(0)]], texture2d<float, access::read_write> acc [[texture(1)]],
                       constant uint& n [[buffer(0)]], uint2 id [[thread_position_in_grid]]) {
  float4 a = n ? acc.read(id) : float4(0);
  acc.write(a + (in.read(id) - a) / float(n + 1), id);
}

// The stored light follows the light outside, and its average forgets as fast as that light moves. Inside, the candles
// still burn when the day has gone
kernel void fadeLight(device half4* cache [[buffer(0)]], constant float4& k [[buffer(1)]],
                      uint i [[thread_position_in_grid]]) {
  half4 v = cache[i];
  if (v.w < 1) return;
  uint q = i / 6;
  float3 p = CACHE_O + (float3(q % CACHE_X, (q / CACHE_X) % CACHE_Y, q / (CACHE_X * CACHE_Y)) + 0.5f) * CACHE_CELL;
  bool in = p.x > -60 && p.x < 49 && p.y < 36 && abs(p.z) < (abs(p.x) < 9 ? 26.0f : p.y > 13.5f ? 7.4f : 15.0f);
  float2 f = in ? k.xy : k.zw;
  cache[i] = half4(half3(float3(v.rgb) * f.x), min(v.w, half(f.y)));
}

// Which windows and candles can each part of the building see, and how much do they give there?
kernel void lightGrid(uint id0 [[thread_position_in_grid]], SCENE_ARGS, constant GridU& Q [[buffer(9)]]) {
  SCENE;
  uint N = U.nWin + U.nCandle, cell = id0 * Q.stride + Q.phase;
  if (N == 0 || cell >= uint(GRID_X * GRID_Y * GRID_Z)) return;
  Rng r = seedRng(uint2(cell, U.frame), 77);
  float3 lo = GRID_O + float3(cell % GRID_X, (cell / GRID_X) % GRID_Y, cell / (GRID_X * GRID_Y)) * GRID_CELL;
  device float* V = vis + size_t(cell) * N;
  device float* C = cdf + size_t(cell) * N;
  float sum = 0;
  float3 mid = lo + GRID_CELL * 0.5f;
  for (uint k = 0; k < N; k++) {
    float g = 0;
    if (k < U.nWin) {
      const device GpuWindow& w = wins[k];
      float3 c = float3(w.o) + 0.5f * (float3(w.u) + float3(w.v)), d = c - mid;
      float d2 = dot(d, d), cl = -dot(float3(w.n), d) / sqrt(d2) + 0.12f;
      if (w.on > 0.5f && cl > 0)
        g = w.area * cl / max(d2, 4.0f) * lum(float3(w.avg) * shIrradiance(U.skySH, -float3(w.n))) / PI * w.open;
    } else {
      const device GpuCandle& c = candles[k - U.nWin];
      float3 d = float3(c.p) - mid;
      g = lum(CANDLE) * c.power * U.candleGain / max(dot(d, d), 0.6f);
    }
    if (g > 0 && (k + U.frame) % Q.every == 0) {
      float s = 0;
      for (uint i = 0; i < Q.rays; i++) {
        float3 p = lo + float3(rnd(r), rnd(r), rnd(r)) * GRID_CELL, q;
        if (k < U.nWin) {
          float2 uv = rnd2(r);
          q = float3(wins[k].o) + float3(wins[k].u) * uv.x + float3(wins[k].v) * uv.y;
        } else q = float3(candles[k - U.nWin].p);
        float3 d = q - p;
        float l = length(d);
        if (l < 0.1f || !blocked(S, p, d / l, l - 0.06f)) s += 1;
      }
      s /= Q.rays;
      V[k] = mix(s, V[k], Q.keep);
    }
    sum += g * (V[k] + 0.012f);
    C[k] = sum;
  }
}

// ---------------------------------------------------------------- air
inline float indoors(float3 p) {  // the inside of the building, for dust in the air
  float ax = p.x - 29.4f, r = length(float2(max(ax, 0.0f), p.z));
  float high = min(min(6.6f - r, 38.6f - p.y), p.x + 69.5f),
        cross_ = min(min(6.6f - abs(p.x), 22.0f - abs(p.z)), 38.6f - p.y),
        low = min(min(14.4f - r, 15.4f - p.y), p.x + 69.5f);
  return saturate(max(max(high, cross_), low) * 2) * step(0.0f, p.y);
}
inline float hgPhase(float c, float g) { return (1 - g * g) / (4 * PI * pow(1 + g * g - 2 * g * c, 1.5f)); }
inline float sliceDepth(float k) { return FOG_NEAR * pow(FOG_FAR / FOG_NEAR, k / FOG_D); }
kernel void fogLight(uint3 id [[thread_position_in_grid]], SCENE_ARGS, texture3d<float> old [[texture(3)]],
                     texture3d<float, access::write> out [[texture(4)]], texture2d<float> tile [[texture(5)]],
                     texture3d<float> dust [[texture(6)]]) {
  // behind everything
  if (sliceDepth(max(0.0f, id.z - 1.0f)) > tile.read(id.xy).r) {
    out.write(float4(0, 0, 0, -1), id);
    return;
  }
  bool fresh = ((id.x + id.y + id.z + U.frame) & 1) == 0 || U.fogKeep <= 0;
  SCENE;
  Rng r = seedRng(uint2(id.x + id.z * 4096, id.y), U.frame * 31u + 5);
  float2 uv = (float2(id.xy) + float2(rnd(r), rnd(r))) / float2(FOG_W, FOG_H) * 2 - 1;
  float z = sliceDepth(id.z + rnd(r));
  float3 p = U.cam + (U.camZ + U.camX * uv.x - U.camY * uv.y) * z, d = normalize(p - U.cam);
  float in = indoors(p),
        swirl = noise.sample(smpRepeat, p / 11.0f + float3(U.time * 0.004f, -U.time * 0.0025f, 0), level(0)).b;
  float sig = U.dust * in * (0.45f + 1.1f * swirl) +
              U.mist * (1 - in) * exp(-max(0.0f, p.y + 6) / 26.0f) * (0.3f + 1.4f * swirl);
  float3 J = 0;
  bool hasOld = false;
  float4 was = 0;
  float thick = 0;
  auto dusty = [&](float3 q) {
    float3 t = (q - DUST_O) / (float3(DUST_X, DUST_Y, DUST_Z) * DUST_CELL);
    return any(t < 0) || any(t > 1) ? 0.0f : dust.sample(smpClamp, t, level(0)).w;
  };
  if (U.dustOn > 0) {
    float fine = noise.sample(smpRepeat, p / 7.3f + float3(0, U.time * 0.03f, 0), level(0)).g;
    thick = dusty(p) * (0.70f + 0.6f * fine);
    sig += thick;
  }
  {
    float zc = sliceDepth(id.z + 0.5f);
    float2 uc = (float2(id.xy) + 0.5f) / float2(FOG_W, FOG_H) * 2 - 1;
    float3 pc = U.cam + (U.camZ + U.camX * uc.x - U.camY * uc.y) * zc;
    float4 h = U.prevViewProj * float4(pc, 1);
    if (h.w > FOG_NEAR && U.fogKeep > 0) {
      float2 q = h.xy / h.w * float2(0.5f, -0.5f) + 0.5f;
      float s = log(h.w / FOG_NEAR) / log(FOG_FAR / FOG_NEAR);
      if (all(q > 0) && all(q < 1) && s > 0 && s < 1) {
        was = old.sample(smpClamp, float3(q, s), level(0));
        hasOld = was.a >= 0 && !any(isnan(was));
      }
    }
  }
  if (hasOld && !fresh) {
    out.write(was, id);
    return;
  }
  float3 D = 0;  // light that dust sends on; its grains are coarse and warm
  if (sig > 1e-6f) {
    int more = thick > 0.004f ? 8 : 1;
    float3 sd = coneDir(U.sunDir, U.sunCos, rnd2(r)), sun = 0;
    auto beside = [&](int i) {
      float2 u = (float2(id.xy) + (i ? float2(rnd(r), rnd(r)) * 2 - 0.5f : float2(rnd(r), rnd(r)))) /
                     float2(FOG_W, FOG_H) * 2 -
                 1;
      return i ? U.cam + (U.camZ + U.camX * u.x - U.camY * u.y) * sliceDepth(id.z + rnd(r) * 1.6f - 0.3f) : p;
    };
    int suns = more > 1 ? 4 : 1;
    for (int i = 0; i < suns; i++) sun += sunThrough(S, beside(i), sd) / suns;
    if (U.dustOn > 0 && max3(sun.x, sun.y, sun.z) > 0) {
      float tau = 0;
      for (int i = 0; i < 9; i++) tau += dusty(p + sd * (1.3f * (i + rnd(r)))) * 1.3f;
      sun *= exp(-tau * 0.8f);
      D += sun * (0.5f * hgPhase(dot(d, sd), 0.55f) + 0.5f / (4 * PI));
    }
    J += sun * hgPhase(dot(d, sd), 0.62f);
    // sky that enters where the vault is open
    if (U.dustOn > 0 && in > 0) {
      float open = 0, a1 = rnd(r);
      for (int i = 0; i < more; i++) {
        float z0 = (i + rnd(r)) / more, a0 = 2 * PI * (a1 + i * 0.618f);
        float3 up = float3(sqrt(1 - z0 * z0) * cos(a0), z0, sqrt(1 - z0 * z0) * sin(a0));
        if (!blocked(S, p, up, 300)) open += exp(-dusty(p + up * 2.5f) * 1.1f) / more;
      }
      float3 e = shIrradiance(U.skySH, float3(0, 1, 0));
      D += mix(e, float3(lum(e)), 0.85f) / (4 * PI) * open;
    }
    int cell = gridCell(p);
    uint N = U.nWin + U.nCandle;
    if (in > 0 && cell >= 0 && N) {
      float3 e = float3(0.95f, 0.95f, 1.0f) * cdf[size_t(cell) * N + N - 1] / (4 * PI) * 0.35f;
      J += e;
      D += e * 2.6f * exp(-thick * 0.35f);
    } else if (in <= 0) J += shIrradiance(U.skySH, float3(0, 1, 0)) / (4 * PI);
  }
  float4 v = float4(J * (sig - thick) + D * float3(1.45f, 1.12f, 0.93f) * thick, sig);
  if (hasOld) v = mix(v, float4(was.rgb * U.lightStep, was.a), U.fogKeep);
  out.write(v, id);
}
kernel void fogTile(uint2 id [[thread_position_in_grid]], texture2d<float> depth [[texture(0)]],
                    texture2d<float, access::write> out [[texture(1)]]) {
  // farthest surface in each column
  uint2 S = uint2(depth.get_width(), depth.get_height()), a = id * S / uint2(FOG_W, FOG_H),
        b = (id + 1) * S / uint2(FOG_W, FOG_H);
  a = max(a, uint2(2)) - 2;
  b = min(b + 2, S);
  float m = 0;
  for (uint y = a.y; y < b.y; y += 2)
    for (uint x = a.x; x < b.x; x += 2) {
      float d = depth.read(uint2(x, y)).r;
      m = max(m, d > 0 ? NEAR / d : 1e6f);
    }
  out.write(float4(m), id);
}
kernel void fogSum(uint2 id [[thread_position_in_grid]], texture3d<float> in [[texture(0)]],
                   texture3d<float, access::write> out [[texture(1)]]) {
  float3 L = 0;
  float T = 1;
  for (uint k = 0; k < FOG_D; k++) {
    float dz = sliceDepth(k + 1) - sliceDepth(k);
    float4 v = 0;
    float w = 0;
    for (int y = -1; y < 2; y++)
      for (int x = -1; x < 2; x++) {
        int2 q = clamp(int2(id) + int2(x, y), int2(0), int2(FOG_W - 1, FOG_H - 1));
        float4 c = in.read(uint3(uint2(q), k));
        if (c.a >= 0) {
          float g = (x ? 1.0f : 2.0f) * (y ? 1.0f : 2.0f);
          v += c * g;
          w += g;
        }
      }
    if (w > 0) v /= w;
    float e = max(v.a, 1e-7f), t = exp(-e * dz);
    L += T * v.rgb / e * (1 - t);
    T *= t;
    out.write(float4(L, T), uint3(id, k));
  }
}
inline float4 fogBefore(texture3d<float> fog, float2 uv, float depth, float xray) {
  // rgb: light of the air in front of a surface, a: share of the light of the surface that passes
  float z = depth > 0 ? NEAR / depth : 1e6f, s = saturate(log(max(z, FOG_NEAR) / FOG_NEAR) / log(FOG_FAR / FOG_NEAR));
  return mix(fog.sample(smpClamp, float3(uv, s), level(0)), float4(0, 0, 0, 1), xray);
}
inline float depthAt(thread Scene& S, float2 uv, bool specks, thread bool& speck) {
  // of the first surface, as the path tracer writes it. A chip that the path tracer did not meet does not count
  float3 d = S.U.camZ + S.U.camX * (uv.x * 2 - 1) - S.U.camY * (uv.y * 2 - 1);
  float z = 1e-3f;
  speck = false;
  for (int i = 0, chips = 0; i < 6; i++) {
    Tracer it;
    it.assume_geometry_type(geometry_type::triangle);
    it.force_opacity(forced_opacity::opaque);
    ray r;
    r.origin = S.U.cam;
    r.direction = d;
    r.min_distance = z + 1e-3f;
    r.max_distance = 1e5f;
    auto h = it.intersect(r, S.as, MASK_SOLID | MASK_GLASS | MASK_FLAME);
    if (h.type == intersection_type::none) return 0;
    z = h.distance;
    const device GpuPrim& P = *(const device GpuPrim*)h.primitive_data;
    if ((S.U.flags & F_CHIPS) && h.user_instance_id >= INST_DYN &&
        isSpeck(S, (P.meta >> 8) + h.user_instance_id - INST_DYN, S.U.cam + d * z)) {
      if (specks) {
        speck = true;
        break;
      }
      if (++chips < 24) i--;
      continue;
    }
    if ((P.meta & 255) != 9 || S.wins[P.meta >> 8].on > 0.5f) break;
  }
  return NEAR / z;
}
// The air is added to the finished large picture, because the noise filter smears dust. At an edge the small picture
// knows the depth only roughly, and thick dust would show its steps: there four rays find the depths. They also find
// the shape of small chips
kernel void fogApply(uint2 id [[thread_position_in_grid]], SCENE_ARGS, texture2d<float> in [[texture(3)]],
                     texture2d<float> depth [[texture(4)]], texture3d<float> fog [[texture(5)]],
                     texture2d<float, access::write> out [[texture(6)]], texture2d<float> near [[texture(7)]],
                     texture2d<float> light [[texture(8)]]) {
  SCENE;
  const float2 size = float2(out.get_width(), out.get_height()), uv = (float2(id) + 0.5f) / size;
  const float3 c = in.sample(smpClamp, uv, level(0)).rgb;
  const int2 most = int2(depth.get_width(), depth.get_height()) - 1;
  const float2 here = uv * float2(most + 1);
  float lo = 1e9f, hi = 0, best = 1.1f;
  uint2 chip = 0;
  for (int y = -1; y < 2; y++)
    for (int x = -1; x < 2; x++) {
      // near: the depth with the chips, and they have a minus sign
      const uint2 q = uint2(clamp(int2(here) + int2(x, y), int2(0), most));
      float v = near.read(q).r;
      if (v < 0) {
        v = -v;
        float e = distance(float2(q) + 0.5f + U.jitter, here);
        if (e < best) {
          best = e;
          chip = q;
        }
      }
      lo = min(lo, v);
      hi = max(hi, v);
    }
  float4 f = fogBefore(fog, uv, depth.sample(smpClamp, uv, level(0)).r, U.xray), a = fogBefore(fog, uv, lo, U.xray),
         b = fogBefore(fog, uv, hi, U.xray);
  float3 now = c * f.a + f.rgb * U.exposure, apart = abs(c * (a.a - b.a) + (a.rgb - b.rgb) * U.exposure);
  const bool chips = best < 1.1f;
  if (U.lensRadius <= 0 && (chips || max3(apart.x, apart.y, apart.z) > 0.05f * max3(now.x, now.y, now.z))) {
    const float3 own = chips ? light.read(chip).rgb : float3(0);
    now = 0;
    for (int i = 0; i < 4; i++) {
      float2 q =
          (float2(id) + float2(i % 2 ? 0.625f : 0.125f, i / 2 ? 0.625f : 0.125f) + float2(i / 2, 1 - i % 2) * 0.25f) /
          size;
      bool is;
      f = fogBefore(fog, q, depthAt(S, q, chips, is), U.xray);
      now += ((is ? own : c) * f.a + f.rgb * U.exposure) / 4;
    }
  }
  out.write(float4(now, 1), id);
}

// Tileable noise: r cloud shape, g cloud detail, b broad mottling, a fine grain
inline float3 grad3(int3 c, int per) {
  c = ((c % per) + per) % per;
  uint h = hash(uint(c.x) + hash(uint(c.y) + hash(uint(c.z) + uint(per) * 31u)));
  float z = 1 - 2 * float(h & 0xffff) / 65535.0f, a = float(h >> 16) / 65535.0f * 2 * PI,
        s = sqrt(max(0.0f, 1 - z * z));
  return float3(s * cos(a), s * sin(a), z);
}
inline float perlin(float3 p, int per) {
  int3 i = int3(floor(p));
  float3 f = p - float3(i), u = f * f * f * (f * (f * 6 - 15) + 10);
  float v[8];
  for (int k = 0; k < 8; k++) {
    int3 o = int3(k & 1, (k >> 1) & 1, k >> 2);
    v[k] = dot(grad3(i + o, per), f - float3(o));
  }
  return mix(mix(mix(v[0], v[1], u.x), mix(v[2], v[3], u.x), u.y), mix(mix(v[4], v[5], u.x), mix(v[6], v[7], u.x), u.y),
             u.z);
}
inline float worley(float3 p, int per) {
  int3 i = int3(floor(p));
  float m = 9;
  for (int x = -1; x < 2; x++)
    for (int y = -1; y < 2; y++)
      for (int z = -1; z < 2; z++) {
        int3 c = i + int3(x, y, z), w = ((c % per) + per) % per;
        uint h = hash(uint(w.x) + hash(uint(w.y) + hash(uint(w.z) + 91u)));
        float3 q = float3(c) + float3(h & 1023, (h >> 10) & 1023, (h >> 20) & 1023) / 1023.0f;
        m = min(m, length_squared(q - p));
      }
  return sqrt(m);
}
// Words in the sky: a letter is seen only where nothing stands or flies in front of it. The depth of the small picture
// knows that, except at edges: there eight rays decide
kernel void wordsBehind(uint2 id [[thread_position_in_grid]], SCENE_ARGS, texture2d<float> sheet [[texture(3)]],
                        texture2d<float, access::write> out [[texture(4)]], texture2d<float> depth [[texture(5)]],
                        constant WordsU& Q [[buffer(9)]]) {
  float4 c = sheet.read(id);
  const float2 at = Q.at + float2(id);
  if (c.a > 0) {
    SCENE;
    const int2 most = int2(depth.get_width(), depth.get_height()) - 1,
               here = int2((at + 0.5f) / Q.size * float2(most + 1));
    int free = 0;
    for (int y = -1; y < 2; y++)
      for (int x = -1; x < 2; x++) free += depth.read(uint2(clamp(here + int2(x, y), int2(0), most))).r <= 0;
    float open = free == 9;
    if (free > 0 && free < 9)
      for (uint i = 0; i < 8; i++) {
        float2 uv = (at + (float2(i, i * 3 % 8) + 0.5f) / 8) / Q.size * 2 - 1;
        open += blocked(S, U.cam, normalize(U.camZ + U.camX * uv.x - U.camY * uv.y), 1e5f) ? 0 : 0.125f;
      }
    c *= open;
  }
  out.write(c, id);
}
kernel void noiseTex(texture3d<float, access::write> out [[texture(0)]], uint3 id [[thread_position_in_grid]]) {
  float3 p = (float3(id) + 0.5f) / float(out.get_width());
  float pf = 0, a = 1, n = 0;
  for (int o = 0, f = 4; o < 5; o++, f *= 2) {
    pf += perlin(p * f, f) * a;
    n += a;
    a *= 0.52f;
  }
  pf = pf / n * 1.5f + 0.5f;
  float w = 1 - (worley(p * 5, 5) * 0.625f + worley(p * 11, 11) * 0.25f + worley(p * 23, 23) * 0.125f),
        wd = 1 - (worley(p * 7, 7) * 0.55f + worley(p * 15, 15) * 0.3f + worley(p * 31, 31) * 0.15f);
  float mot = 0;
  a = 1;
  n = 0;
  for (int o = 0, f = 5; o < 5; o++, f *= 2) {
    mot += perlin(p * f + 3.7f * o, f) * a;
    n += a;
    a *= 0.6f;
  }
  float fine = 0;
  a = 1;
  n = 0;
  for (int o = 0, f = 14; o < 3; o++, f *= 2) {
    fine += perlin(p * f, f) * a;
    n += a;
    a *= 0.75f;
  }
  out.write(float4(saturate(mix(pf, w, 0.45f) * 1.05f), saturate(wd), saturate(mot * 0.95f + 0.5f),
                   saturate(fine * 0.75f + 0.5f)),
            id);
}

// Ray speed inside the building: random rays, each continues from where it lands
kernel void rayBench(uint2 id [[thread_position_in_grid]], SCENE_ARGS, device atomic_uint* sum [[buffer(9)]]) {
  Rng r = seedRng(id, 3);
  float3 o = float3(-55 + 50 * rnd(r), 1 + 30 * rnd(r), -5 + 10 * rnd(r));
  float z = 1 - 2 * rnd(r), a = 2 * PI * rnd(r);
  float3 d = float3(sqrt(1 - z * z) * cos(a), z, sqrt(1 - z * z) * sin(a));
  uint n = 0;
  for (int i = 0; i < 8; i++) {
    Tracer it;
    it.assume_geometry_type(geometry_type::triangle);
    it.force_opacity(forced_opacity::opaque);
    ray q;
    q.origin = o;
    q.direction = d;
    q.min_distance = 1e-3f;
    q.max_distance = 1e4f;
    auto h = it.intersect(q, as, MASK_SOLID);
    if (h.type == intersection_type::none) break;
    n++;
    const device GpuPrim& P = *(const device GpuPrim*)h.primitive_data;
    float3 m = octDecode(P.n0);
    if (dot(m, d) > 0) m = -m;
    o = o + d * h.distance + m * 2e-3f;
    d = cosineDir(m, rnd2(r));
  }
  atomic_fetch_add_explicit(sum, n, memory_order_relaxed);
}

// Copies the stones that are on their way into one list of triangles, each stone turned and moved
struct MoveU {
  uint stones, tris;
};
kernel void moveStones(uint id [[thread_position_in_grid]], constant MoveU& Q [[buffer(0)]],
                       const device GpuDyn* dyn [[buffer(1)]], const device packed_float3* pos [[buffer(2)]],
                       const device uint* idx [[buffer(3)]], const device GpuPrim* prim [[buffer(4)]],
                       device packed_float3* outPos [[buffer(5)]], device GpuPrim* outPrim [[buffer(6)]]) {
  uint lo = 0, hi = Q.stones - 1;
  while (lo < hi) {
    uint m = (lo + hi + 1) / 2;
    if (dyn[m].out <= id) lo = m;
    else hi = m - 1;
  }
  const device GpuDyn& D = dyn[lo];
  uint t = D.first + (id - D.out);
  float3x3 R = float3x3(D.now[0].xyz, D.now[1].xyz, D.now[2].xyz);
  for (int k = 0; k < 3; k++) outPos[id * 3 + k] = (D.now * float4(float3(pos[idx[t * 3 + k]]), 1)).xyz;
  GpuPrim P = prim[t];
  P.n0 = octEncode(normalize(R * octDecode(P.n0)));
  P.n1 = octEncode(normalize(R * octDecode(P.n1)));
  P.n2 = octEncode(normalize(R * octDecode(P.n2)));
  P.meta = (P.meta & 255) | ((lo - D.base) << 8);
  outPrim[id] = P;
}
