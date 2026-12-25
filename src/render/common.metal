#pragma once
#include <metal_stdlib>
#include <metal_raytracing>
#include "shared.h"
using namespace metal;
using namespace raytracing;

constant float PI = 3.14159265358979f;
typedef intersector<triangle_data, instancing> Tracer;
constexpr sampler smpRepeat(coord::normalized, address::repeat, filter::linear, mip_filter::linear);
constexpr sampler smpClamp(coord::normalized, address::clamp_to_edge, filter::linear, mip_filter::linear);
constexpr sampler smpGlass(coord::normalized, address::clamp_to_edge, filter::linear, mip_filter::linear,
                           max_anisotropy(8));
constexpr sampler smpSky(coord::normalized, s_address::repeat, t_address::clamp_to_edge, filter::linear);

struct Rng {
  uint s;
};
inline uint pcg(thread Rng& r) {
  r.s = r.s * 747796405u + 2891336453u;
  uint w = ((r.s >> ((r.s >> 28) + 4)) ^ r.s) * 277803737u;
  return (w >> 22) ^ w;
}
inline float rnd(thread Rng& r) { return float(pcg(r) >> 8) * (1.0f / 16777216.0f); }
inline float2 rnd2(thread Rng& r) {
  float a = rnd(r);
  return float2(a, rnd(r));
}
inline uint hash(uint x) {
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return x;
}
inline Rng seedRng(uint2 p, uint f) {
  Rng r;
  r.s = hash(p.x + hash(p.y + hash(f)));
  return r;
}
inline float lum(float3 c) { return dot(c, float3(0.2126f, 0.7152f, 0.0722f)); }
inline float sq(float x) { return x * x; }

inline float3 octDecode(uint e) {
  float2 u = float2(float(short(e & 0xffff)), float(short(e >> 16))) / 32767.0f;
  float3 n = float3(u, 1 - abs(u.x) - abs(u.y));
  float t = max(-n.z, 0.0f);
  n.xy += select(float2(t), float2(-t), n.xy >= 0);
  return normalize(n);
}
inline uint octEncode(float3 n) {
  n /= abs(n.x) + abs(n.y) + abs(n.z);
  float2 u = n.z >= 0 ? n.xy : (1 - abs(n.yx)) * select(float2(-1), float2(1), n.xy >= 0);
  int2 q = int2(round(clamp(u, -1.0f, 1.0f) * 32767.0f));
  return (uint(q.x) & 0xffff) | (uint(q.y) << 16);
}
inline void basis(float3 n, thread float3& t, thread float3& b) {
  float s = n.z >= 0 ? 1.0f : -1.0f, a = -1.0f / (s + n.z), c = n.x * n.y * a;
  t = float3(1 + s * n.x * n.x * a, s * c, -s * n.x);
  b = float3(c, s + n.y * n.y * a, -n.y);
}
inline float3 cosineDir(float3 n, float2 u) {
  float3 t, b;
  basis(n, t, b);
  float r = sqrt(u.x), a = 2 * PI * u.y;
  return normalize(t * (r * cos(a)) + b * (r * sin(a)) + n * sqrt(max(0.0f, 1 - u.x)));
}
inline float3 coneDir(float3 n, float cosMax, float2 u) {
  float3 t, b;
  basis(n, t, b);
  float c = 1 - u.x * (1 - cosMax), s = sqrt(max(0.0f, 1 - c * c)), a = 2 * PI * u.y;
  return normalize(t * (s * cos(a)) + b * (s * sin(a)) + n * c);
}
// the sky map: its upper part shows the sky, with rows that lie closer and closer towards the horizon
constant float SKY_UP = 0.8f;
inline float2 skyUV(float3 d) {
  float e = asin(clamp(d.y, -1.0f, 1.0f)) / (PI / 2);
  return float2(atan2(d.z, d.x) / (2 * PI) + 0.5f, e >= 0 ? SKY_UP * (1 - sqrt(e)) : SKY_UP - (1 - SKY_UP) * e);
}
inline float3 skyDirFromUV(float2 uv) {
  float p = (uv.x - 0.5f) * 2 * PI,
        e = (uv.y < SKY_UP ? sq(1 - uv.y / SKY_UP) : (SKY_UP - uv.y) / (1 - SKY_UP)) * PI / 2;
  return float3(cos(e) * cos(p), sin(e), cos(e) * sin(p));
}
inline float3 shIrradiance(constant simd_float3* c, float3 n) {
  float x = n.x, y = n.y, z = n.z;
  float3 r = c[0] * 0.886227f + 2 * 0.511664f * (c[1] * y + c[2] * z + c[3] * x) +
             2 * 0.429043f * (c[4] * x * y + c[5] * y * z + c[7] * x * z) + c[6] * (0.743125f * z * z - 0.247708f) +
             c[8] * 0.429043f * (x * x - y * y);
  return max(r, 0.0f);
}
