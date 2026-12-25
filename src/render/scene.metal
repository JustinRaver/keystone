#pragma once
#include "common.metal"

struct Scene {
  instance_acceleration_structure as;
  constant FrameU& U;
  const device GpuWindow* wins;
  const device GpuCandle* candles;
  const device GpuInst* inst;
  texture2d<float> sky;
  texture3d<float> noise;
  texture2d_array<float> glass;
  device float* cdf;    // per grid cell: running sum of what each window and candle can give there
  device float* vis;    // per grid cell: how much of each light is visible
  device half4* cache;  // bounced light: root of the irradiance, number of samples
  const device GpuDyn* dyn;
};
#define SCENE_ARGS                                                                                                    \
  constant FrameU &U [[buffer(0)]], instance_acceleration_structure as [[buffer(1)]],                                 \
      const device GpuWindow *wins [[buffer(2)]], const device GpuCandle *candles [[buffer(3)]],                      \
      const device GpuInst *inst [[buffer(4)]], device float *cdf [[buffer(5)]], device float *vis [[buffer(6)]],     \
      device half4 *cache [[buffer(7)]], const device GpuDyn *dyn [[buffer(8)]], texture2d<float> sky [[texture(0)]], \
      texture3d<float> noise [[texture(1)]], texture2d_array<float> glass [[texture(2)]]
#define SCENE \
  Scene S { as, U, wins, candles, inst, sky, noise, glass, cdf, vis, cache, dyn }
// q: where this point is when its stone lies in place
struct Hit {
  float t;
  float3 p, n, q;
  uint mat, seed, inst, slot;
};
struct Surf {
  float3 alb, n, emit;
  float rough, metal, f0;
};

inline Hit trace(thread Scene& S, float3 o, float3 d, float tmin, float tmax, uint mask, thread bool& ok) {
  Tracer it;
  it.assume_geometry_type(geometry_type::triangle);
  it.force_opacity(forced_opacity::opaque);
  ray r;
  r.origin = o;
  r.direction = d;
  r.min_distance = tmin;
  r.max_distance = tmax;
  auto h = it.intersect(r, S.as, mask);
  Hit H;
  ok = h.type != intersection_type::none;
  H.t = h.distance;
  H.p = o + d * h.distance;
  H.n = -d;
  H.mat = 0;
  H.seed = 0;
  H.inst = 0;
  H.slot = 0;
  H.q = H.p;
  if (!ok) return H;
  const device GpuPrim& P = *(const device GpuPrim*)h.primitive_data;
  float2 b = h.triangle_barycentric_coord;
  H.n = normalize(octDecode(P.n0) * (1 - b.x - b.y) + octDecode(P.n1) * b.x + octDecode(P.n2) * b.y);
  H.mat = P.meta & 255;
  H.seed = P.meta >> 8;
  H.inst = h.user_instance_id;
  H.q = H.p;
  // a stone on its way: normals are already turned
  if (H.inst >= INST_DYN) {
    H.slot = H.seed + H.inst - INST_DYN;
    H.inst = INST_DYN;
    H.seed = S.dyn[H.slot].seed;
    H.q = (S.dyn[H.slot].home * float4(H.p, 1)).xyz;
  } else if (H.inst) {
    float4x4 m = S.inst[H.inst].now;
    H.n = normalize((m * float4(H.n, 0)).xyz);
  }
  if (dot(H.n, d) > 0) H.n = -H.n;
  return H;
}
inline bool blocked(thread Scene& S, float3 o, float3 d, float tmax) {
  Tracer it;
  it.assume_geometry_type(geometry_type::triangle);
  it.force_opacity(forced_opacity::opaque);
  it.accept_any_intersection(true);
  ray r;
  r.origin = o;
  r.direction = d;
  r.min_distance = 1e-3f;
  r.max_distance = tmax;
  return it.intersect(r, S.as, MASK_SOLID).type != intersection_type::none;
}

// ---------------------------------------------------------------- glass
inline float4 glassTexel(thread Scene& S, uint k, float3 p, float wide) {
  // the mean colour of a spot, `wide` metres across
  const device GpuWindow& w = S.wins[k];
  float3 q = p - float3(w.o), u = float3(w.u), v = float3(w.v);
  float2 uv = float2(dot(q, u) / dot(u, u), 1 - dot(q, v) / dot(v, v));
  float4 c = S.glass.sample(smpGlass, uv, w.tex, gradient2d(float2(wide / length(u), 0), float2(0, wide / length(v))));
  return float4(c.rgb * c.rgb, c.a);
}
inline float3 farAir(thread Scene& S, float3 d) {
  float a = (atan2(d.z, d.x) / (2 * PI) + 0.5f) * 16;
  int i = int(floor(a));
  float f = a - i;
  return mix(S.U.horizon[i & 15], S.U.horizon[(i + 1) & 15], f);
}
inline float3 glassGlow(thread Scene& S, uint k, float3 inward) {  // daylight that the thick old glass scatters
  const device GpuWindow& w = S.wins[k];
  float3 n = float3(w.n), side = dot(n, inward) > 0 ? -n : n;
  float3 E = shIrradiance(S.U.skySH, side) * w.open + S.U.sunE * max(0.0f, dot(side, S.U.sunDir));
  return dot(n, inward) > 0 ? E / PI : float3(0);
}
inline float3 sunThrough(thread Scene& S, float3 p, float3 d, thread float& way) {
  // sunlight at a point: blocked, free, or coloured by glass; way: the distance to that glass
  if (lum(S.U.sunE) < 1e-7f) return 0;
  if (blocked(S, p, d, 1e4f)) return 0;
  float3 T = 1;
  float3 o = p;
  float far = 0;
  for (int i = 0; i < 4; i++) {
    bool ok;
    Hit h = trace(S, o, d, 1e-3f, 400, MASK_GLASS, ok);
    if (!ok) break;
    far += h.t;
    if (S.wins[h.seed].on > 0.5f) {
      float4 g = glassTexel(S, h.seed, h.p, far * 0.0055f);
      T *= g.rgb * (1 - S.U.glassScatter);
    }
    if (lum(T) < 1e-5f) return 0;
    o = h.p;
  }
  way = max(way, far);
  return T * S.U.sunE;
}
inline float3 sunThrough(thread Scene& S, float3 p, float3 d) {
  float way = 0;
  return sunThrough(S, p, d, way);
}

// ---------------------------------------------------------------- materials
inline float noiseB(thread Scene& S, float3 p, float scale, float foot) {
  return S.noise.sample(smpRepeat, p / scale, level(log2(max(foot * 128 / scale, 1e-3f)))).b;
}
inline float noiseA(thread Scene& S, float3 p, float scale, float foot) {
  return S.noise.sample(smpRepeat, p / scale, level(log2(max(foot * 128 / scale, 1e-3f)))).a;
}
inline float stoneHeight(thread Scene& S, float3 p, float3 dirv, float foot) {
  float h = (noiseB(S, p, 0.55f, foot) - 0.5f) * 0.0090f + (noiseA(S, p, 0.13f, foot) - 0.5f) * 0.0016f;
  if (foot < 0.006f) h += sin(dot(p, dirv) * 300 + noiseB(S, p, 0.4f, foot) * 14) * 0.00022f * (1 - foot / 0.006f);
  return h;
}
inline float3 bump(thread Scene& S, float3 p, float3 n, uint seed, float foot, float k) {
  float3 t, b;
  basis(n, t, b);
  float a = float(seed & 255) * 0.0245f;
  float3 dv = t * cos(a) + b * sin(a);
  float e = max(foot * 0.7f, 0.0012f), h0 = stoneHeight(S, p, dv, foot);
  float hx = stoneHeight(S, p + t * e, dv, foot) - h0, hy = stoneHeight(S, p + b * e, dv, foot) - h0;
  return normalize(n - (t * hx + b * hy) * (k / e));
}
inline Surf surface(thread Scene& S, Hit h, float foot, bool full) {
  Surf s;
  s.n = h.n;
  s.emit = 0;
  s.metal = 0;
  s.f0 = 0.04f;
  s.rough = 0.85f;
  s.alb = 0.5f;
  float3 p = h.q;
  float r0 = float(h.seed & 255) / 255.0f, r1 = float((h.seed >> 8) & 255) / 255.0f,
        r2 = float((h.seed >> 16) & 255) / 255.0f;
  switch (h.mat) {
    case 0:
    case 1:
    case 2:
    case 23: {  // limestone: inside, outside, vault skin, carved
      float big = noiseB(S, p, 5.3f, foot), mid = noiseB(S, p, 0.9f, foot), fine = noiseA(S, p, 0.16f, foot);
      float3 a = mix(float3(0.600f, 0.532f, 0.425f), float3(0.545f, 0.497f, 0.418f), r1);
      a *= 0.90f + 0.20f * r0;
      a *= 0.86f + 0.28f * mid;
      a *= 0.94f + 0.12f * fine;
      a *= mix(float3(1), float3(1.03f, 0.985f, 0.93f), big);
      if (h.mat == 2) a = mix(a, float3(0.655f, 0.605f, 0.515f), 0.6f);
      if (h.mat == 23) a = a * 1.04f;
      if (h.mat == 1) {  // rain, soot and lichen
        float streak = noiseB(S, float3(p.x * 1.0f, p.y * 0.10f, p.z * 1.0f), 1.7f, foot), up = saturate(h.n.y);
        float patch = smoothstep(0.38f, 0.66f, noiseB(S, p + 3.1f, 14.0f, foot)),
              grime =
                  saturate(streak * 1.7f - 0.55f + 0.7f * (mid - 0.5f)) * (1 - 0.35f * up) * (0.25f + 0.75f * patch);
        a = mix(a, float3(0.500f, 0.440f, 0.340f) * (0.82f + 0.36f * r0), 0.65f);
        a *= mix(1.0f, 0.52f, grime);
        a = mix(a, float3(0.20f, 0.20f, 0.13f), up * smoothstep(0.45f, 0.75f, mid) * 0.6f);
        a *= mix(1.0f, 0.62f, S.U.wet);
        s.rough = mix(0.88f, 0.35f, S.U.wet * (0.4f + 0.6f * up));
      }
      s.alb = a;
      s.rough = min(s.rough, 0.82f - 0.10f * fine);
      if (full && foot < 0.03f) s.n = bump(S, p, h.n, h.seed, foot, 1.0f);
      break;
    }
    case 3:
    case 4: {  // polished floor
      float mid = noiseB(S, p, 0.8f, foot), vein = abs(noiseB(S, p + mid, 1.9f, foot) - 0.5f) * 2,
            fine = noiseA(S, p, 0.12f, foot);
      float3 a = h.mat == 3 ? mix(float3(0.56f, 0.49f, 0.385f), float3(0.62f, 0.565f, 0.47f), r0)
                            : mix(float3(0.085f, 0.082f, 0.083f), float3(0.125f, 0.112f, 0.105f), r0);
      a *= 0.84f + 0.32f * mid;
      a = mix(a, a * (h.mat == 3 ? 0.72f : 2.0f), smoothstep(0.10f, 0.0f, vein) * 0.55f);
      s.alb = a;
      s.f0 = 0.045f;
      s.rough = 0.19f + 0.20f * mid + 0.06f * fine + 0.05f * r1;
      if (full) {
        float3 tilt = float3(r1 - 0.5f, 0, r2 - 0.5f) * 0.006f;
        s.n = normalize(h.n + tilt);
        if (foot < 0.02f) s.n = bump(S, p, s.n, h.seed, foot, 0.10f);
      }
      break;
    }
    case 5: {
      float mid = noiseB(S, p, 1.6f, foot), st = noiseB(S, float3(p.x, p.y * 0.15f, p.z), 1.1f, foot);  // lead
      s.alb = float3(0.27f, 0.29f, 0.31f) * (0.7f + 0.5f * mid) * (0.9f + 0.2f * r0);
      s.alb = mix(s.alb, float3(0.42f, 0.44f, 0.44f), smoothstep(0.55f, 0.8f, st) * 0.5f);
      s.f0 = 0.16f;
      s.rough = 0.50f + 0.2f * mid;
      break;
    }
    case 6:
    case 21:
    case 22: {  // timber: the grain runs along the piece
      uint ax = (h.seed >> 22) & 3;
      float3 k = ax == 0   ? float3(0.055f, 1, 1)
                 : ax == 1 ? float3(1, 0.055f, 1)
                           : float3(1, 1, 0.055f),
             q = p * k + r0 * 17;
      float broad = noiseB(S, q, 0.42f, foot), grain = noiseB(S, q + 3.3f, 0.075f, foot),
            fine = noiseA(S, q, 0.022f, foot),
            ring = 0.5f + 0.5f * sin((broad * 5 + dot(q, float3(1.1f, 0.7f, 0.9f)) * 3) * 6.0f);
      float3 a = h.mat == 6    ? float3(0.150f, 0.078f, 0.038f)
                 : h.mat == 21 ? float3(0.155f, 0.098f, 0.055f)
                               : float3(0.42f, 0.30f, 0.17f);
      s.alb = a * (0.50f + 0.40f * broad + 0.26f * grain + 0.16f * fine + 0.12f * ring) * (0.82f + 0.36f * r1);
      s.alb = mix(s.alb, s.alb * float3(1.18f, 0.92f, 0.78f), ring * 0.35f);
      s.rough = h.mat == 6 ? 0.36f + 0.18f * grain : 0.78f;
      break;
    }
    // iron
    case 7:
      s.alb = float3(0.045f, 0.042f, 0.040f);
      s.f0 = 0.10f;
      s.rough = 0.48f;
      break;
    // gilding
    case 8: {
      float k = noiseB(S, p, 0.35f, foot);
      s.alb = float3(1.0f, 0.71f, 0.29f) * (0.75f + 0.25f * k);
      s.metal = 1;
      s.rough = 0.22f + 0.22f * k;
      break;
    }
    case 10: {  // meadow near the town; strips of field, hedges and woods beyond it
      float a = noiseB(S, p, 37, foot), c = noiseB(S, p, 7.0f, foot), f = noiseA(S, p, 1.3f, foot);
      float3 g = mix(float3(0.075f, 0.105f, 0.028f), float3(0.17f, 0.16f, 0.060f), saturate(a * 1.4f - 0.3f));
      g *= mix(float3(1), float3(1.25f, 1.0f, 0.75f), S.U.season);
      {  // the lanes between the rows of houses, worn to bare earth
        float2 w = p.xz - float2(-14, 0);
        float an = atan2(w.y, w.x), len = length(w),
              edge = min(64.0f / max(abs(cos(an)), 1e-4f), 34.0f / max(abs(sin(an)), 1e-4f)), dd = len - edge;
        if (an < 0) an += 2 * PI;
        const float L[9] = {0.18f, 0.92f, 1.55f, 2.35f, 3.14f, 3.93f, 4.62f, 5.35f, 5.98f};
        float lane = 1e6f;
        for (int i = 0; i < 9; i++) {
          float k = abs(an - L[i]);
          k = min(k, 2 * PI - k);
          lane = min(lane, k * len);
        }
        float ringd = abs(fract((dd - 41.5f) / 31.0f + 0.5f) - 0.5f) * 31.0f,
              wob = (noiseB(S, p, 5.0f, foot) - 0.5f) * 3.2f + (f - 0.5f) * 0.9f;
        float bare = 0;
        if (dd > 2 && dd < 264)
          bare = max(smoothstep(3.6f, 2.2f, min(lane, ringd) + wob),
                     0.55f * smoothstep(8.0f, 3.0f, min(lane, ringd) + 2 * wob));
        if (dd < 8) bare = max(bare, 0.7f * smoothstep(2.6f, 0.5f, abs(dd - 4.5f) + wob));
        if (S.U.site > 0) {
          float2 q = abs(p.xz - float2(-20, 0)) - float2(66, 29.0f);
          float e = max(q.x, q.y);
          bare = max(bare, S.U.site * smoothstep(1.5f, -1.5f, e + 2.2f * wob));
        }
        float mid = noiseB(S, p, 2.1f, foot);
        g = mix(g, mix(float3(0.24f, 0.185f, 0.125f), float3(0.33f, 0.275f, 0.20f), mid) * mix(1.0f, 0.6f, S.U.wet),
                bare);
      }
      float far = smoothstep(290.0f, 420.0f, length(p.xz - float2(-14, 0)));
      if (far > 0) {
        float2 w = p.xz + 60 * (float2(noiseB(S, p, 900, foot), noiseB(S, p + 71.0f, 1100, foot)) - 0.5f);
        float2 big = floor(w / 260);
        uint hb = hash(uint(int(big.x) + 4096) * 7919u + uint(int(big.y) + 4096));
        float an = float(hb & 255) * 0.0123f;
        float2 q = float2(cos(an) * w.x - sin(an) * w.y, sin(an) * w.x + cos(an) * w.y) / float2(42, 118);
        float2 id = floor(q), fr = fract(q);
        uint h2 = hash(uint(int(id.x) + 9000) * 6151u + uint(int(id.y) + 9000) + hb);
        float k = float(h2 & 255) / 255.0f;
        float3 field = k < 0.35f   ? float3(0.105f, 0.135f, 0.040f)
                       : k < 0.55f ? float3(0.255f, 0.205f, 0.085f)
                       : k < 0.72f ? float3(0.165f, 0.120f, 0.075f)
                       : k < 0.88f ? float3(0.075f, 0.105f, 0.032f)
                                   : float3(0.30f, 0.255f, 0.10f);
        float2 ed = min(fr, 1 - fr) * float2(42, 118);
        float hedge = smoothstep(4.5f, 1.5f, min(ed.x, ed.y));
        field = mix(field * (0.8f + 0.4f * c), float3(0.030f, 0.046f, 0.016f), hedge * 0.85f);
        float wood =
            smoothstep(0.55f, 0.62f, noiseB(S, p + 300.0f, 1700, foot) + 0.10f * (noiseB(S, p, 120, foot) - 0.5f));
        field = mix(field,
                    mix(float3(0.028f, 0.044f, 0.016f), float3(0.085f, 0.052f, 0.018f), S.U.season * 0.8f) *
                        (0.5f + 1.0f * noiseB(S, p, 26, foot)),
                    wood);
        g = mix(g, field, far);
      }
      s.alb = g * (0.55f + 0.55f * c + 0.35f * f);
      s.rough = 0.95f;
      s.f0 = 0.02f;
      break;
    }
    case 11: {
      float a = noiseB(S, p, 9, foot), f = noiseA(S, p, 1.1f, foot);
      s.alb = mix(float3(0.23f, 0.165f, 0.10f), float3(0.33f, 0.26f, 0.175f), a) * (0.75f + 0.5f * f);
      s.rough = 0.95f;
      break;
    }
    // plaster
    case 12: {
      float a = noiseB(S, p, 2.3f, foot);
      float3 c = r2 < 0.45f   ? float3(0.66f, 0.59f, 0.47f)
                 : r2 < 0.65f ? float3(0.64f, 0.48f, 0.31f)
                 : r2 < 0.80f ? float3(0.60f, 0.42f, 0.33f)
                 : r2 < 0.92f ? float3(0.56f, 0.53f, 0.46f)
                              : float3(0.50f, 0.36f, 0.22f);
      float st = noiseB(S, float3(p.x, p.y * 0.2f, p.z), 0.9f, foot);
      s.alb = c * (0.62f + 0.35f * a + 0.22f * st) * (0.88f + 0.2f * r1);
      s.rough = 0.92f;
      break;
    }
    // roof tile
    case 13: {
      float a = noiseB(S, p, 1.4f, foot);
      float3 c = r2 < 0.62f   ? mix(float3(0.30f, 0.125f, 0.070f), float3(0.235f, 0.120f, 0.078f), r2 / 0.62f)
                 : r2 < 0.84f ? float3(0.215f, 0.150f, 0.105f)
                              : float3(0.30f, 0.245f, 0.150f);
      float moss = smoothstep(0.62f, 0.80f, noiseB(S, p + 9.0f, 3.1f, foot));
      s.alb = c * (0.72f + 0.45f * r0) * (0.62f + 0.6f * a);
      s.alb = mix(s.alb, float3(0.12f, 0.13f, 0.05f), moss * 0.55f);
      s.rough = 0.85f;
      break;
    }
    // flame
    case 14:
      s.alb = 0;
      s.emit = float3(1.0f, 0.55f, 0.20f) * 5200 * S.U.candleGain;
      break;
    // organ pipes
    case 15: {
      float k = noiseB(S, p, 0.9f, foot);
      s.alb = float3(0.66f, 0.65f, 0.62f) * (0.85f + 0.2f * k);
      s.metal = 1;
      s.rough = 0.24f + 0.12f * k;
      break;
    }
    // cloth
    case 16:
      s.alb = float3(0.095f, 0.070f, 0.055f) * (0.6f + 0.8f * r0);
      s.rough = 0.95f;
      s.f0 = 0.02f;
      break;
    // wax
    case 17:
      s.alb = float3(0.80f, 0.72f, 0.55f);
      s.rough = 0.45f;
      break;
    case 18: {
      float a = noiseB(S, p, 2.2f, foot), f = noiseA(S, p, 0.5f, foot);
      s.alb = mix(float3(0.30f, 0.27f, 0.22f), float3(0.38f, 0.34f, 0.27f), r0) * (0.7f + 0.35f * a + 0.2f * f);
      s.alb *= mix(1.0f, 0.55f, S.U.wet);
      s.rough = mix(0.85f, 0.18f, S.U.wet * smoothstep(0.35f, 0.65f, a));
      break;
    }
    case 19: {
      float a = noiseB(S, p, 3.0f, foot);
      s.alb = mix(mix(float3(0.055f, 0.085f, 0.022f), float3(0.115f, 0.125f, 0.035f), r0),
                  mix(float3(0.26f, 0.105f, 0.022f), float3(0.33f, 0.20f, 0.035f), r1), S.U.season) *
              (0.6f + 0.8f * a);
      s.rough = 0.8f;
      break;
    }
    case 20:
      s.alb = float3(0.02f, 0.035f, 0.04f);
      s.rough = 0.08f;
      break;
    // a lit window in the town
    case 24:
      s.alb = 0.03f;
      s.emit = float3(1.0f, 0.50f, 0.17f) * 0.42f * S.U.candleGain * S.U.night * (r0 < 0.6f ? 0.3f + r1 : 0.0f);
      s.rough = 0.3f;
      break;
    default: break;
  }
  if (S.U.snow > 0 && h.mat != 9 && h.mat != 14 && h.mat != 20 && h.mat != 3 && h.mat != 4 && h.mat != 0 &&
      h.mat != 2 && h.mat != 6 && h.mat != 8 && h.mat != 15 && h.mat != 24) {
    float up = h.n.y + 0.35f * (noiseB(S, p, 1.7f, foot) - 0.5f) + 0.22f * (noiseA(S, p, 0.4f, foot) - 0.5f),
          k = smoothstep(1.02f - 0.72f * S.U.snow, 1.16f - 0.72f * S.U.snow, up);
    s.alb = mix(s.alb, float3(0.80f, 0.83f, 0.88f), k);
    s.rough = mix(s.rough, 0.9f, k);
  }
  return s;
}

// ---------------------------------------------------------------- reflection model
inline float ggxD(float nh, float a) {
  float a2 = a * a, d = nh * nh * (a2 - 1) + 1;
  return a2 / (PI * d * d);
}
inline float smithG(float nl, float nv, float a) {
  float a2 = a * a;
  float l = nl + sqrt(a2 + (1 - a2) * nl * nl), v = nv + sqrt(a2 + (1 - a2) * nv * nv);
  return 1.0f / max(l * v, 1e-7f);
}
inline float3 fresnel(float3 f0, float c) {
  float k = 1 - c, k2 = k * k;
  return f0 + (1 - f0) * (k2 * k2 * k);
}
inline float3 specF0(Surf s) { return mix(float3(s.f0), s.alb, s.metal); }
inline float3 evalSpec(Surf s, float3 v, float3 l) {  // times cos
  float nl = dot(s.n, l), nv = max(1e-3f, dot(s.n, v));
  if (nl <= 0) return 0;
  float3 h = normalize(v + l);
  float a = max(0.02f, s.rough * s.rough);
  return fresnel(specF0(s), saturate(dot(v, h))) * (ggxD(saturate(dot(s.n, h)), a) * smithG(nl, nv, a) * nl);
}
inline float3 sampleVNDF(float3 v, float a, float2 u) {
  float3 vh = normalize(float3(a * v.x, a * v.y, v.z));
  float l2 = dot(vh.xy, vh.xy);
  float3 t1 = l2 > 0 ? float3(-vh.y, vh.x, 0) / sqrt(l2) : float3(1, 0, 0), t2 = cross(vh, t1);
  float r = sqrt(u.x), ph = 2 * PI * u.y, x = r * cos(ph), y = r * sin(ph), s = 0.5f * (1 + vh.z);
  y = (1 - s) * sqrt(max(0.0f, 1 - x * x)) + s * y;
  float3 nh = x * t1 + y * t2 + sqrt(max(0.0f, 1 - x * x - y * y)) * vh;
  return normalize(float3(a * nh.x, a * nh.y, max(0.0f, nh.z)));
}
inline float3 envApprox(float3 f0, float rough, float nv) {  // share of light that the glossy layer returns
  float4 c0 = float4(-1, -0.0275f, -0.572f, 0.022f), c1 = float4(1, 0.0425f, 1.04f, -0.04f), r = rough * c0 + c1;
  float a = min(r.x * r.x, exp2(-9.28f * nv)) * r.x + r.y;
  float2 ab = float2(-1.04f, 1.04f) * a + r.zw;
  return f0 * ab.x + ab.y;
}

// ---------------------------------------------------------------- lights
inline float flicker(float t, uint k) {
  float a = float(hash(k) & 1023);
  return 0.86f + 0.09f * sin(t * 9.1f + a) + 0.05f * sin(t * 23.7f + a * 3.1f);
}
constant float3 CANDLE = float3(1.0f, 0.60f, 0.27f);
inline int gridCell(float3 p) {
  int3 c = int3(floor((p - GRID_O) / GRID_CELL));
  if (any(c < 0) || c.x >= GRID_X || c.y >= GRID_Y || c.z >= GRID_Z) return -1;
  return (c.z * GRID_Y + c.y) * GRID_X + c.x;
}
inline float3 windowRadiance(thread Scene& S, uint k, float3 d, bool detail) {
  // light that comes in through a window against direction d
  const device GpuWindow& w = S.wins[k];
  return S.sky.sample(smpSky, skyUV(d), level(0)).rgb * w.open * (1 - S.U.glassScatter) +
         glassGlow(S, k, -d) * S.U.glassScatter;
}
// Irradiance at a point from one light, picked in proportion to what each light can give here.
inline float3 areaLight(thread Scene& S, float3 p, float3 n, thread Rng& r, int M, thread float3& toLight,
                        thread bool& isCandle) {
  constant FrameU& U = S.U;
  uint N = U.nWin + U.nCandle;
  isCandle = false;
  if (N == 0) return 0;
  int cell = gridCell(p + n * 0.25f + (float3(rnd(r), rnd(r), rnd(r)) - 0.5f) * GRID_CELL);
  if (cell < 0) {
    cell = gridCell(p + n * 0.25f);
    if (cell < 0) return 0;
  }
  const device float* C = S.cdf + size_t(cell) * N;
  float total = C[N - 1];
  if (!(total > 0)) return 0;
  float sum = 0, ps = 0;
  uint ks = 0;
  float3 qs = 0;
  for (int i = 0; i < M; i++) {
    float x = rnd(r) * total;
    uint lo = 0, hi = N - 1;
    while (lo < hi) {
      uint m = (lo + hi) / 2;
      if (C[m] > x) hi = m;
      else lo = m + 1;
    }
    uint k = lo;
    float pk = (C[k] - (k ? C[k - 1] : 0.0f)) / total;
    if (pk <= 0) continue;
    float3 q;
    float ph, wt;
    if (k < U.nWin) {
      const device GpuWindow& w = S.wins[k];
      float2 uv = rnd2(r);
      q = float3(w.o) + float3(w.u) * uv.x + float3(w.v) * uv.y;
      float3 d = q - p;
      float d2 = dot(d, d);
      d /= sqrt(d2);
      float cs = dot(n, d), cl = -dot(float3(w.n), d);
      if (cs <= 0 || cl <= 0) continue;
      ph = lum(windowRadiance(S, k, d, false) * float3(w.avg)) * cs * cl / max(d2, 0.05f);
      wt = ph * w.area / pk;
    } else {
      const device GpuCandle& c = S.candles[k - U.nWin];
      q = float3(c.p);
      float3 d = q - p;
      float d2 = max(dot(d, d), 0.01f), cs = dot(n, d) / sqrt(d2);
      if (cs <= 0) continue;
      ph = lum(CANDLE) * c.power * U.candleGain * cs / d2;
      wt = ph / pk;
    }
    sum += wt;
    if (rnd(r) * sum < wt) {
      ps = ph;
      ks = k;
      qs = q;
    }
  }
  if (ps <= 0) return 0;
  float W = sum / (M * ps);
  if (ks < U.nWin) {
    const device GpuWindow& w = S.wins[ks];
    float3 d = qs - p;
    float d2 = dot(d, d), dist = sqrt(d2);
    d /= dist;
    toLight = d;
    if (blocked(S, p, d, dist - 0.02f)) return 0;
    return glassTexel(S, ks, qs, 0.25f).rgb * windowRadiance(S, ks, d, true) *
           (dot(n, d) * -dot(float3(w.n), d) / max(d2, 0.05f)) * W;
  }
  uint c = ks - U.nWin;
  isCandle = true;
  float3 q = qs + float3(rnd(r) - 0.5f, rnd(r) - 0.5f, rnd(r) - 0.5f) * float3(0.02f, 0.05f, 0.02f), d = q - p;
  float d2 = max(dot(d, d), 0.01f), dist = sqrt(d2);
  d /= dist;
  toLight = d;
  float cs = dot(n, d);
  if (cs <= 0 || blocked(S, p, d, dist - 0.06f)) return 0;
  return CANDLE * S.candles[c].power * U.candleGain * flicker(U.time, c) / d2 * cs * W;
}

// ---------------------------------------------------------------- bounced light, stored in the world
inline int cacheSlot(float3 p, float3 n) {
  int3 c = int3(floor((p - CACHE_O) / CACHE_CELL));
  if (any(c < 0) || c.x >= CACHE_X || c.y >= CACHE_Y || c.z >= CACHE_Z) return -1;
  float3 a = abs(n);
  int f = a.x > a.y && a.x > a.z ? (n.x > 0 ? 0 : 1) : a.y > a.z ? (n.y > 0 ? 2 : 3) : (n.z > 0 ? 4 : 5);
  return ((c.z * CACHE_Y + c.y) * CACHE_X + c.x) * 6 + f;
}
inline float4 cacheRead(thread Scene& S, float3 p, float3 n, thread Rng& r) {
  // a random shift of place and direction blends neighbouring cells
  float3 j = float3(rnd(r), rnd(r), rnd(r)) - 0.5f, k = float3(rnd(r), rnd(r), rnd(r)) - 0.5f;
  j -= n * dot(j, n);
  int s = cacheSlot(p + n * 0.06f + j * CACHE_CELL, normalize(n + k * 0.5f));
  if (s < 0) return 0;
  float4 v = float4(S.cache[s]);
  if (v.w < 1) {
    s = cacheSlot(p + n * 0.06f, n);
    v = float4(S.cache[s]);
  }
  return float4(v.rgb * v.rgb, v.w);
}
inline void cacheWrite(thread Scene& S, float3 p, float3 n, float3 E) {
  int s = cacheSlot(p + n * 0.06f, n);
  if (s < 0) return;
  float4 v = float4(S.cache[s]);
  float c = min(v.w + 1, S.U.cacheN);
  float3 e = v.rgb * v.rgb;
  e += (E - e) / c;
  S.cache[s] = half4(float4(sqrt(max(e, 0.0f)), c));
}

inline float3 skyBehind(thread Scene& S, float3 d) {  // smooth between the cells of the map
  float2 size = float2(S.sky.get_width(), S.sky.get_height()), p = skyUV(d) * size - 0.5f, f = fract(p), i = p - f;
  float2 w0 = (1 - f) * (1 - f) * (1 - f) / 6, w1 = (4 - 6 * f * f + 3 * f * f * f) / 6, w3 = f * f * f / 6,
         w2 = 1 - w0 - w1 - w3, g0 = w0 + w1, g1 = w2 + w3, a = (i - 0.5f + w1 / g0) / size,
         b = (i + 1.5f + w3 / g1) / size;
  auto at = [&](float2 q) { return S.sky.sample(smpSky, q, level(0)).rgb; };
  return (at(float2(a.x, a.y)) * g0.x + at(float2(b.x, a.y)) * g1.x) * g0.y +
         (at(float2(a.x, b.y)) * g0.x + at(float2(b.x, b.y)) * g1.x) * g1.y;
}
