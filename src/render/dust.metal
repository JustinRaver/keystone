// Air with dust in it: moved by falling stones, pushed out by impacts, kept free of divergence, stopped by walls.
// State: xyz velocity (m/s), w extinction (1/m).
#include "common.metal"
constant int3 DN = int3(DUST_X, DUST_Y, DUST_Z);
typedef texture3d<float> Tex;
typedef texture3d<float, access::write> Out;
constexpr sampler smpZero(coord::normalized, address::clamp_to_zero, filter::linear);
inline float3 dustUV(float3 cell) { return (cell + 0.5f) / float3(DN); }
inline float solidAt(Tex s, int3 c) {
  if (c.y < 0) return 1;
  if (any(c < 0) || any(c >= DN)) return 0;
  return s.read(uint3(c)).r;
}
inline float4 stateAt(Tex t, int3 c) {
  if (any(c < 0) || any(c >= DN)) return 0;
  return t.read(uint3(c));
}
kernel void dustCurl(uint3 id [[thread_position_in_grid]], Tex v [[texture(0)]], Out o [[texture(1)]]) {
  int3 c = int3(id);
  float3 x = stateAt(v, c + int3(1, 0, 0)).xyz - stateAt(v, c - int3(1, 0, 0)).xyz,
         y = stateAt(v, c + int3(0, 1, 0)).xyz - stateAt(v, c - int3(0, 1, 0)).xyz,
         z = stateAt(v, c + int3(0, 0, 1)).xyz - stateAt(v, c - int3(0, 0, 1)).xyz;
  float3 w = float3(y.z - z.y, z.x - x.z, x.y - y.x) / (2 * DUST_CELL);
  o.write(float4(w, length(w)), id);
}
kernel void dustMove(uint3 id [[thread_position_in_grid]], Tex v [[texture(0)]], Out o [[texture(1)]],
                     Tex curl [[texture(2)]], Tex solid [[texture(3)]], constant DustU& Q [[buffer(0)]],
                     const device half4* push [[buffer(1)]], const device half2* add [[buffer(2)]]) {
  int3 c = int3(id);
  float3 p = float3(id);
  size_t k = (size_t(id.z) * DUST_Y + id.y) * DUST_X + id.x;
  float s = solid.read(id).r;
  // half a step back, then a whole one
  float4 here = v.read(id);
  float3 mid = p - here.xyz * (0.5f * Q.dt / DUST_CELL);
  float3 u = v.sample(smpZero, dustUV(mid), level(0)).xyz;
  float3 back = p - u * (Q.dt / DUST_CELL);
  float4 n = v.sample(smpZero, dustUV(back), level(0));
  // Dust keeps its edges: the error of one step there and back is taken off
  float3 sink = float3(0, Q.sink * Q.dt / DUST_CELL, 0);
  float3 b2 = back + sink;
  float d0 = v.sample(smpZero, dustUV(b2), level(0)).w;
  float3 f = p + u * (Q.dt / DUST_CELL) - sink;
  float there = v.sample(smpZero, dustUV(f), level(0)).w;
  float est = d0 + 0.5f * (here.w - 0.5f * (d0 + there)) * 0.6f;
  int3 q = int3(floor(b2));
  float lo = 1e9f, hi = 0;
  for (int i = 0; i < 8; i++) {
    float w = stateAt(v, q + int3(i & 1, (i >> 1) & 1, i >> 2)).w;
    lo = min(lo, w);
    hi = max(hi, w);
  }
  n.w = clamp(est, lo, hi) * Q.decay;
  // Small whirls that the cells would smooth away
  float4 w = curl.read(id);
  float3 g = float3(stateAt(curl, c + int3(1, 0, 0)).w - stateAt(curl, c - int3(1, 0, 0)).w,
                    stateAt(curl, c + int3(0, 1, 0)).w - stateAt(curl, c - int3(0, 1, 0)).w,
                    stateAt(curl, c + int3(0, 0, 1)).w - stateAt(curl, c - int3(0, 0, 1)).w);
  float gl = length(g);
  if (gl > 1e-4f) n.xyz += cross(g / gl, w.xyz) * (Q.curl * DUST_CELL * Q.dt);
  // air that carries dust is heavier
  n.y -= min(n.w, 6.0f) * 0.55f * Q.dt;
  n.xyz *= exp(-0.12f * Q.dt);
  float4 a = float4(push[k]);
  n.xyz = mix(n.xyz, a.xyz, saturate(a.w));
  n.w += add[k].x;
  if (s > 0.5f) n = float4(0);
  o.write(n, id);
}
kernel void dustDiv(uint3 id [[thread_position_in_grid]], Tex v [[texture(0)]], Tex solid [[texture(1)]],
                    Out o [[texture(2)]], const device half2* add [[buffer(2)]], constant DustU& Q [[buffer(0)]]) {
  int3 c = int3(id);
  size_t k = (size_t(id.z) * DUST_Y + id.y) * DUST_X + id.x;
  float d = 0;
  const int3 e[3] = {int3(1, 0, 0), int3(0, 1, 0), int3(0, 0, 1)};
  for (int i = 0; i < 3; i++) {
    float a = solidAt(solid, c + e[i]) > 0.5f ? 0 : stateAt(v, c + e[i])[i],
          b = solidAt(solid, c - e[i]) > 0.5f ? 0 : stateAt(v, c - e[i])[i];
    d += a - b;
  }
  o.write(float4(d / (2 * DUST_CELL) - add[k].y), id);
}
kernel void dustPress(uint3 id [[thread_position_in_grid]], Tex p [[texture(0)]], Tex div [[texture(1)]],
                      Tex solid [[texture(2)]], Out o [[texture(3)]]) {
  if (solid.read(id).r > 0.5f) {
    o.write(float4(0), id);
    return;
  }
  int3 c = int3(id);
  float s = 0, n = 0;
  const int3 e[6] = {int3(1, 0, 0), int3(-1, 0, 0), int3(0, 1, 0), int3(0, -1, 0), int3(0, 0, 1), int3(0, 0, -1)};
  for (int i = 0; i < 6; i++) {
    if (solidAt(solid, c + e[i]) > 0.5f) continue;
    n += 1;
    s += stateAt(p, c + e[i]).r;
  }
  o.write(float4(n > 0 ? (s - div.read(id).r * DUST_CELL * DUST_CELL) / n : 0), id);
}
kernel void dustFlow(uint3 id [[thread_position_in_grid]], Tex v [[texture(0)]], Tex p [[texture(1)]],
                     Tex solid [[texture(2)]], Out o [[texture(3)]]) {
  float4 n = v.read(id);
  if (solid.read(id).r > 0.5f) {
    o.write(float4(0, 0, 0, n.w), id);
    return;
  }
  int3 c = int3(id);
  float here = p.read(id).r;
  float3 g;
  const int3 e[3] = {int3(1, 0, 0), int3(0, 1, 0), int3(0, 0, 1)};
  for (int i = 0; i < 3; i++) {
    bool sa = solidAt(solid, c + e[i]) > 0.5f, sb = solidAt(solid, c - e[i]) > 0.5f;
    float a = sa ? here : stateAt(p, c + e[i]).r, b = sb ? here : stateAt(p, c - e[i]).r;
    g[i] = (a - b) / (2 * DUST_CELL);
  }
  n.xyz -= g;
  for (int i = 0; i < 3; i++) {
    if (solidAt(solid, c + e[i]) > 0.5f) n[i] = min(n[i], 0.0f);
    if (solidAt(solid, c - e[i]) > 0.5f) n[i] = max(n[i], 0.0f);
  }
  n.xyz = clamp(n.xyz, -40.0f, 40.0f);
  if (any(isnan(n))) n = 0;
  o.write(n, id);
}
kernel void dustClear(uint3 id [[thread_position_in_grid]], Out a [[texture(0)]], Out b [[texture(1)]],
                      Out p [[texture(2)]], Out q [[texture(3)]]) {
  a.write(float4(0), id);
  b.write(float4(0), id);
  p.write(float4(0), id);
  q.write(float4(0), id);
}
