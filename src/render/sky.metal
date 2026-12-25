#include "common.metal"
// Atmosphere: Rayleigh, Mie and ozone, with a table for light scattered many times. Clouds are marched through 3D
// noise.
constant float RG = 6360e3, RT = 6460e3;
constant float3 BR = float3(5.802e-6, 13.558e-6, 33.1e-6);
constant float BMS = 3.996e-6, BME = 8.4e-6;
constant float3 BO = float3(0.650e-6, 1.881e-6, 0.085e-6);
constant float3 SUN = float3(128, 124, 118);

inline float sphereHit(float3 o, float3 d, float r) {
  float b = dot(o, d), c = dot(o, o) - r * r, k = b * b - c;
  if (k < 0) return -1;
  k = sqrt(k);
  float t = -b - k;
  return t > 0 ? t : -b + k;
}
inline void medium(float h, thread float3& sR, thread float& sM, thread float3& ext) {
  float r = exp(-h / 8000), m = exp(-h / 1200), o = max(0.0f, 1 - abs(h - 25000) / 15000);
  sR = BR * r;
  sM = BMS * m;
  ext = sR + BME * m + BO * o;
}
kernel void transLUT(texture2d<float, access::write> out [[texture(0)]], uint2 id [[thread_position_in_grid]]) {
  float2 uv = (float2(id) + 0.5f) / float2(out.get_width(), out.get_height());
  float mu = uv.x * 2 - 1, h = uv.y * uv.y * (RT - RG);
  float3 p = float3(0, RG + h, 0), d = float3(sqrt(max(0.0f, 1 - mu * mu)), mu, 0);
  float t = sphereHit(p, d, RT);
  float3 od = 0;
  for (int i = 0; i < 48; i++) {
    float3 q = p + d * (t * (i + 0.5f) / 48);
    float3 a, e;
    float m;
    medium(max(0.0f, length(q) - RG), a, m, e);
    od += e * t / 48;
  }
  bool ground = sphereHit(p, d, RG) > 0 && mu < 0;
  out.write(float4(ground ? float3(0) : exp(-od), 1), id);
}
inline float3 transTo(texture2d<float> T, float3 p, float3 d) {
  float r = length(p), h = max(0.0f, r - RG);
  return T.sample(smpClamp, float2(dot(p / r, d) * 0.5f + 0.5f, sqrt(h / (RT - RG)))).rgb;
}
kernel void multiLUT(texture2d<float> T [[texture(0)]], texture2d<float, access::write> out [[texture(1)]],
                     uint2 id [[thread_position_in_grid]]) {
  float2 uv = (float2(id) + 0.5f) / 32;
  float mu = uv.x * 2 - 1;
  float3 p = float3(0, RG + 20 + uv.y * (RT - RG - 40), 0), sd = float3(sqrt(1 - mu * mu), mu, 0);
  float3 L2 = 0, F = 0;
  for (int k = 0; k < 64; k++) {
    float z = 1 - 2 * (k + 0.5f) / 64, a = k * 2.39996f, s = sqrt(1 - z * z);
    float3 d = float3(s * cos(a), z, s * sin(a));
    float tg = sphereHit(p, d, RG), t = tg > 0 ? tg : sphereHit(p, d, RT);
    float3 tr = 1, l = 0, f = 0;
    for (int i = 0; i < 20; i++) {
      float dt = t / 20;
      float3 q = p + d * (t * (i + 0.5f) / 20), sR, e;
      float sM;
      medium(max(0.0f, length(q) - RG), sR, sM, e);
      float3 st = exp(-e * dt), sc = sR + sM, in = (1 - st) / max(e, 1e-9f) * tr;
      l += sc * transTo(T, q, sd) * in / (4 * PI);
      f += sc * in;
      tr *= st;
    }
    if (tg > 0) {
      float3 q = p + d * tg;
      l += tr * transTo(T, q, sd) * max(0.0f, dot(normalize(q), sd)) * 0.3f / PI;
    }
    L2 += l / 64;
    F += f / 64;
  }
  out.write(float4(L2 / (1 - min(F, 0.98f)), 1), id);
}

struct SkyU {
  float3 sun, moon;
  float cloud, cloudTime, haze, moonPhase;
  float storm, flash;
  uint steps, turn, fast, pad0, pad1, pad2;
  float3 viewX, viewY, viewZ;
};

inline float cloudDensity(texture3d<float> N, float3 p, constant SkyU& u, bool fine) {
  float h = (p.y - 1100) / 2300;
  if (h < 0 || h > 1) return 0;
  float3 w = p + float3(u.cloudTime * 22, 0, u.cloudTime * 7);
  float base = N.sample(smpRepeat, w * float3(1.0 / 21000, 1.0 / 14000, 1.0 / 21000), level(0)).r * 0.62f +
               N.sample(smpRepeat, w / 7300 + float3(0, u.cloudTime * 0.0006f, 0), level(0)).r * 0.38f;
  float shape = smoothstep(0.0f, 0.12f, h) * smoothstep(1.0f, 0.35f, h);
  float d = base * (0.75f + 0.25f * shape) - (1 - u.cloud) * 0.62f - 0.20f;
  d *= shape * 3.2f;
  if (d <= 0) return 0;
  if (fine)
    d -= (N.sample(smpRepeat, w / 1700 + float3(0, -u.cloudTime * 0.002f, 0), level(0)).g * 0.22f +
          N.sample(smpRepeat, w / 520, level(0)).g * 0.10f) *
         (1 - 0.5f * h);
  return max(0.0f, d);
}
inline float hg(float c, float g) { return (1 - g * g) / (4 * PI * pow(1 + g * g - 2 * g * c, 1.5f)); }
inline float3 atmosphere(texture2d<float> T, texture2d<float> M, float3 d, float3 sd, float haze, thread float3& tr,
                         float tmax) {
  float3 p = float3(0, RG + 150, 0);
  float tg = sphereHit(p, d, RG), t = tg > 0 && d.y < 0 ? tg : sphereHit(p, d, RT);
  t = min(t, tmax);
  float c = dot(d, sd), pr = 3.0f / (16 * PI) * (1 + c * c), pm = hg(c, 0.78f);
  float3 L = 0;
  tr = 1;
  float tp = 0;
  for (int i = 0; i < 28; i++) {
    float tn = t * sq((i + 1) / 28.0f), dt = tn - tp;
    float3 q = p + d * (tp + dt * 0.5f);
    tp = tn;
    float3 sR, e;
    float sM;
    float h = max(0.0f, length(q) - RG);
    medium(h, sR, sM, e);
    sM *= 1 + haze * 6;
    e += BME * haze * 6 * exp(-h / 1200);
    float3 ts = transTo(T, q, sd),
           ms = M.sample(smpClamp, float2(dot(normalize(q), sd) * 0.5f + 0.5f, h / (RT - RG))).rgb;
    float3 S = (sR * pr + sM * pm) * ts + (sR + sM) * ms, st = exp(-e * dt);
    L += tr * S * (1 - st) / max(e, 1e-9f);
    tr *= st;
  }
  return L;
}
kernel void skyMap(constant SkyU& u [[buffer(0)]], texture2d<float> T [[texture(0)]], texture2d<float> M [[texture(1)]],
                   texture3d<float> N [[texture(2)]], texture2d<float, access::write> out [[texture(3)]],
                   uint2 id [[thread_position_in_grid]]) {
  float2 uv = (float2(id) + 0.5f) / float2(out.get_width(), out.get_height());
  float3 d = skyDirFromUV(uv);
  if (u.turn && ((id.x >> 3) + (id.y >> 3) * 3 + u.turn) % 8) {
    // small tiles take turns; in fast changes all tiles in view are new in every picture
    float z = dot(d, u.viewZ), x = dot(d, u.viewX) / dot(u.viewX, u.viewX), y = dot(d, u.viewY) / dot(u.viewY, u.viewY);
    if (!u.fast || z <= 0 || max(abs(x), abs(y)) > 1.15f * z) return;
  }
  float3 sd = normalize(u.sun), dd = d;
  dd.y = max(dd.y, 0.004f);
  dd = normalize(dd);
  float3 tr;
  float3 L = atmosphere(T, M, dd, sd, u.haze, tr, 1e9f) * SUN;
  float3 P0 = float3(0, RG, 0);
  // Night sky: moonlight scattered the same way, and stars
  float3 md = normalize(u.moon), tm;
  float moonI = 2.2e-3f * u.moonPhase;
  L += atmosphere(T, M, dd, md, u.haze, tm, 1e9f) * SUN * moonI * float3(0.75f, 0.9f, 1.15f);
  float day = saturate(sd.y * 8 + 1);
  if (day < 0.8f) {
    float3 g = floor(dd * 190);
    uint h = hash(uint(g.x + 500) + hash(uint(g.y + 500) + hash(uint(g.z + 500))));
    float s = float(h & 0xffff) / 65535.0f;
    float3 c = (g + 0.5f) / 190;
    if (s > 0.987f)
      L += tr * (1 - day) * smoothstep(0.0017f, 0.0f, length(normalize(c) - dd)) * sq((s - 0.987f) / 0.013f) * 0.10f *
           mix(float3(1, 0.8f, 0.6f), float3(0.7f, 0.85f, 1.2f), float(h >> 24) / 255.0f);
    float mc = dot(dd, md);
    if (mc > 0.99996f) L += tr * 1.6f * float3(1, 0.96f, 0.88f) * u.moonPhase;
  }
  // Clouds
  if (dd.y > 0.012f && u.cloud > 0.01f) {
    float t0 = 1100 / dd.y, t1 = 3400 / dd.y;
    t0 = min(t0, 90000.0f);
    t1 = min(t1, 110000.0f);
    const int NS = u.steps;
    float dt = (t1 - t0) / NS, trans = 1;
    float3 C = 0;
    float j = float(hash(id.x + hash(id.y)) & 1023) / 1024.0f;
    bool useMoon = sd.y < -0.06f;
    float3 kd = useMoon ? md : sd;
    float3 key =
        SUN * (useMoon ? moonI * float3(0.75f, 0.9f, 1.15f) : float3(1)) * transTo(T, P0 + float3(0, 2500, 0), kd);
    float3 amb = (atmosphere(T, M, float3(0, 1, 0), sd, 0, tm, 1e9f) * SUN + 2e-4f) * 1.1f * PI;
    float cs = dot(dd, kd), ph = mix(hg(cs, 0.75f), hg(cs, -0.15f), 0.45f), depthAcc = 0, wAcc = 0;
    for (int i = 0; i < NS && trans > 0.02f; i++) {
      float t = t0 + (i + j) * dt;
      float3 p = dd * t;
      float den = cloudDensity(N, p, u, true);
      if (den <= 0.001f) continue;
      float sig = den * 0.020f * (1 + u.storm), od = 0;
      for (int k = 0; k < 5; k++)
        od += cloudDensity(N, p + kd * (90 + 260.0f * k * (1 + k * 0.35f)), u, false) * (120 + 200 * k);
      od *= 0.012f * (1 + u.storm);
      float h = (p.y - 1100) / 2300;
      float3 li = key * (exp(-od) * ph + exp(-od * 0.28f) * 0.045f) * 1.6f +
                  amb * mix(0.25f, 1.0f, h) / (4 * PI) * (1 - 0.65f * u.storm) + float3(0.7f, 0.8f, 1.0f) * u.flash * 6;
      float st = exp(-sig * dt);
      C += trans * (1 - st) * li;
      wAcc += trans * (1 - st);
      depthAcc += trans * (1 - st) * t;
      trans *= st;
    }
    if (wAcc > 0.001f) {
      float dist = depthAcc / wAcc;
      float3 ta;
      float3 air = atmosphere(T, M, dd, sd, u.haze, ta, dist) * SUN;
      C = C * ta + air * (1 - trans);
    }
    float fade = smoothstep(0.012f, 0.06f, dd.y);
    L = mix(L, L * trans + C, fade);
  }
  if (d.y < 0) {  // land seen from far away
    float3 g = L * 0.0f;
    float3 e = SUN * transTo(T, P0 + float3(0, 100, 0), sd) * max(0.0f, sd.y) +
               atmosphere(T, M, float3(0, 1, 0), sd, 0, tm, 1e9f) * SUN * PI * 0.8f;
    g = e * float3(0.10f, 0.12f, 0.055f) / PI;
    L = mix(L, g, smoothstep(0.0f, -0.10f, d.y));
  }
  out.write(float4(max(L, 0.0f), 1), id);
}
// Nine numbers that describe the light of the whole sky on a surface, and the sunlight that reaches the ground. Each
// thread adds up one row: a single thread would wait for thousands of samples, one after the other
kernel void skySH(texture2d<float> S [[texture(0)]], texture2d<float> T [[texture(1)]], constant SkyU& u [[buffer(0)]],
                  device simd_float3* out [[buffer(1)]], threadgroup float3* row [[threadgroup(0)]],
                  uint y [[thread_position_in_threadgroup]]) {
  float3 c[9];
  for (int k = 0; k < 9; k++) c[k] = 0;
  const int W = 128, H = SKY_ROWS;
  for (int x = 0; x < W; x++) {
    float t = (y + 0.5f) / H * PI, p = (x + 0.5f) / W * 2 * PI;
    float3 d = float3(sin(t) * cos(p), cos(t), sin(t) * sin(p));
    float w = sin(t) * (PI / H) * (2 * PI / W);
    float3 L = S.sample(smpSky, skyUV(d), level(0)).rgb * w;
    c[0] += L * 0.282095f;
    c[1] += L * 0.488603f * d.y;
    c[2] += L * 0.488603f * d.z;
    c[3] += L * 0.488603f * d.x;
    c[4] += L * 1.092548f * d.x * d.y;
    c[5] += L * 1.092548f * d.y * d.z;
    c[6] += L * 0.315392f * (3 * d.z * d.z - 1);
    c[7] += L * 1.092548f * d.x * d.z;
    c[8] += L * 0.546274f * (d.x * d.x - d.y * d.y);
  }
  for (int k = 0; k < 9; k++) row[y * 9 + k] = c[k];
  if (y < 16) {
    float3 h = 0;
    for (int i = -4; i <= 4; i++)
      for (int j = 0; j < 5; j++) {
        float p = ((y + i * 0.16f) / 16 - 0.5f) * 2 * PI, e = (0.006f + 0.011f * j) * PI;
        h += S.sample(smpSky, skyUV(float3(cos(e) * cos(p), sin(e), cos(e) * sin(p))), level(0)).rgb;
      }
    out[12 + y] = h / 45;
  }
  threadgroup_barrier(mem_flags::mem_threadgroup);
  if (y) return;
  for (int k = 0; k < 9; k++) {
    float3 s = 0;
    for (int j = 0; j < H; j++) s += row[j * 9 + k];
    out[k] = s;
  }
  float3 P0 = float3(0, RG + 50, 0);
  float3 sd = normalize(u.sun), md = normalize(u.moon);
  out[9] = SUN * transTo(T, P0, sd) * exp(-u.haze * 0.35f / max(0.05f, sd.y));
  out[10] = SUN * transTo(T, P0, md) * 2.2e-3f * u.moonPhase * float3(0.75f, 0.9f, 1.15f);
}
kernel void cloudShade(constant SkyU& u [[buffer(0)]], constant simd_float3& key [[buffer(1)]],
                       device float* out [[buffer(2)]], texture3d<float> N [[texture(0)]],
                       uint i [[thread_position_in_grid]]) {
  float od = 0;
  float3 d = normalize(key);
  if (d.y > 0.02f)
    for (int k = 0; k < 40; k++) {
      float h = 1100 + 2300 * (k + 0.5f) / 40;
      float3 p = d * (h / d.y);
      od += cloudDensity(N, p, u, false) * 2300 / 40 / d.y;
    }
  out[0] = exp(-min(od * 0.020f * 0.5f, 8.0f));
}
