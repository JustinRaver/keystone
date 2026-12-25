#include "common.metal"
kernel void meterLight(texture2d<float> in [[texture(0)]], device float4* out [[buffer(0)]],
                       constant float& show [[buffer(1)]], threadgroup float4* row [[threadgroup(0)]],
                       uint y [[thread_position_in_threadgroup]]) {
  // show: from the numbers of the picture to the light that the eye sees. Each thread reads one row
  const int N = METER_ROWS;
  float s = 0, w = 0, hi = 0;
  float3 tone = 0;
  for (int x = 0; x < N; x++) {
    float2 uv = (float2(x, y) + 0.5f) / N;
    float3 v = in.sample(smpClamp, uv, level(0)).rgb;
    float l = lum(v);
    if (isnan(l) || isinf(l)) continue;
    tone += v / (0.05f / show + l);
    float c = exp(-2.2f * length_squared(uv - 0.5f));
    s += c * log(max(l, 1e-6f));
    w += c;
    hi = max(hi, l);
  }
  row[2 * y] = float4(tone, 0);
  row[2 * y + 1] = float4(s, w, hi, 0);
  threadgroup_barrier(mem_flags::mem_threadgroup);
  if (y) return;
  for (int j = 1; j < N; j++) {
    tone += row[2 * j].xyz;
    s += row[2 * j + 1].x;
    w += row[2 * j + 1].y;
    hi = max(hi, row[2 * j + 1].z);
  }
  out[0] = float4(exp(s / max(w, 1e-5f)), hi, 0, 0);
  out[1] = float4(tone / float(N * N), 0);
}
kernel void bloomDown(texture2d<float> in [[texture(0)]], texture2d<float, access::write> out [[texture(1)]],
                      constant float& show [[buffer(0)]], uint2 id [[thread_position_in_grid]]) {
  // show > 0: the first step, where single bright points count less
  float2 t = 1.0f / float2(in.get_width(), in.get_height()),
         uv = (float2(id) + 0.5f) / float2(out.get_width(), out.get_height());
  float3 s = 0;
  float w = 0;
  const float2 o[13] = {{0, 0},  {-1, -1}, {1, -1},  {-1, 1}, {1, 1},  {-2, 0}, {2, 0},
                        {0, -2}, {0, 2},   {-2, -2}, {2, -2}, {-2, 2}, {2, 2}};
  const float k[13] = {.125, .125, .125, .125, .125, .0625, .0625, .0625, .0625, .03125, .03125, .03125, .03125};
  for (int i = 0; i < 13; i++) {
    float3 c = in.sample(smpClamp, uv + o[i] * t, level(0)).rgb;
    if (any(isnan(c))) c = 0;
    c = max(c, 0.0f);
    float q = k[i];
    if (show > 0) {
      c = min(c, 400 / show);
      q /= 1 + lum(c) * show;
    }
    s += c * q;
    w += q;
  }
  out.write(float4(s / w, 1), id);
}
kernel void bloomUp(texture2d<float> lo [[texture(0)]], texture2d<float> hi [[texture(1)]],
                    texture2d<float, access::write> out [[texture(2)]], uint2 id [[thread_position_in_grid]]) {
  float2 t = 1.0f / float2(lo.get_width(), lo.get_height()),
         uv = (float2(id) + 0.5f) / float2(out.get_width(), out.get_height());
  float3 s = 0;
  for (int y = -1; y < 2; y++)
    for (int x = -1; x < 2; x++)
      s += lo.sample(smpClamp, uv + float2(x, y) * t, level(0)).rgb * (x == 0 ? 2.0f : 1.0f) * (y == 0 ? 2.0f : 1.0f) /
           16;
  out.write(float4(mix(hi.read(id).rgb, s, 0.62f), 1), id);
}
// When a near thing moves on, the noise filter sees by itself which points behind it are new, but not when this thing
// has left the picture: then a shade of it stays at the edge for a while. A new point gets a motion from outside the
// picture, because such a point has no past
kernel void setFree(texture2d<float> depth [[texture(0)]], texture2d<float> motion [[texture(1)]],
                    texture2d<float> depthWas [[texture(2)]], texture2d<float, access::write> out [[texture(3)]],
                    uint2 id [[thread_position_in_grid]]) {
  const float2 size = float2(out.get_width(), out.get_height()), step = motion.read(id).xy,
               was = float2(id) + 0.5f + step;
  bool free = false;
  // something nearer was here
  if (all(was >= 0) && all(was < size)) {
    const int2 c = int2(was);
    float far = 1;
    for (int k = 0; k < 9; k++)
      far = min(far, depthWas.read(uint2(clamp(c + int2(k % 3 - 1, k / 3 - 1), int2(0), int2(size) - 1))).r);
    free = far > depth.read(id).r * 1.25f;
  }
  out.write(float4(free ? size * 3 : step, 0, 0), id);
}
// After a restart the noise filter needs some pictures. Until then the last picture stays; follow: it is seen from the
// new place of the camera
kernel void carry(texture2d<float> now [[texture(0)]], texture2d<float> held [[texture(1)]],
                  texture2d<float> depth [[texture(2)]], texture2d<float> heldDepth [[texture(3)]],
                  texture2d<float, access::write> out [[texture(4)]], constant FrameU& U [[buffer(0)]],
                  constant HoldU& H [[buffer(1)]], uint2 id [[thread_position_in_grid]]) {
  const float near = NEAR, far = 1e5f;
  float2 uv = (float2(id) + 0.5f) / float2(out.get_width(), out.get_height()), at = uv;
  float w = H.keep;
  if (H.follow) {
    float d = depth.read(uint2(uv * float2(depth.get_width(), depth.get_height()))).r;
    d = d > near / far ? near / d : far;
    float2 q = uv * 2 - 1;
    float3 p = U.cam + (U.camZ + U.camX * q.x - U.camY * q.y) * d;
    float4 h = H.viewProj * float4(p, 1);
    at = 0.5f + 0.5f * float2(h.x, -h.y) / max(h.w, 1e-4f);
    // not from another surface, and not from the edge of a nearer one
    if (h.w < near || any(at < 0) || any(at > 1)) w = 0;
    else {
      int2 n = int2(heldDepth.get_width(), heldDepth.get_height()), c = int2(at * float2(n));
      float least = 1, front = far;
      for (int k = 0; k < 9; k++) {
        int2 o = clamp(c + int2(k % 3 - 1, k / 3 - 1), 0, n - 1);
        float e = heldDepth.read(uint2(o)).r;
        e = e > near / far ? near / e : far;
        least = min(least, abs(e - h.w) / h.w);
        front = min(front, e);
      }
      w *= (1 - smoothstep(.02f, .05f, least)) * smoothstep(.90f, .95f, front / h.w);
    }
  }
  out.write(float4(mix(now.read(id).rgb, held.sample(smpClamp, at, level(0)).rgb, w), 1), id);
}
// Blurred versions of the painted glass. The pictures hold square roots of the light, but light itself must be averaged
kernel void glassDown(texture2d_array<float, access::read> in [[texture(0)]],
                      texture2d_array<float, access::write> out [[texture(1)]], uint3 id [[thread_position_in_grid]]) {
  float4 s = 0;
  for (uint k = 0; k < 4; k++) {
    float4 c = in.read(min(id.xy * 2 + uint2(k & 1, k >> 1), uint2(in.get_width(), in.get_height()) - 1), id.z);
    s += float4(c.rgb * c.rgb, c.a) / 4;
  }
  out.write(float4(sqrt(s.rgb), s.a), id.xy, id.z);
}
// Film-like response: keeps colour in bright glass, rolls off softly
inline float3 filmic(float3 x) {
  const float3x3 A = float3x3(float3(0.842479062253094f, 0.0423282422610123f, 0.0423756549057051f),
                              float3(0.0784335999999992f, 0.878468636469772f, 0.0784336f),
                              float3(0.0792237451477643f, 0.0791661274605434f, 0.879142973793104f));
  x = A * x;
  x = clamp(log2(max(x, 1e-10f)), -12.47393f, 4.026069f);
  x = (x + 12.47393f) / (4.026069f + 12.47393f);
  float3 x2 = x * x, x4 = x2 * x2;
  return 15.5f * x4 * x2 - 40.14f * x4 * x + 31.96f * x4 - 6.868f * x2 * x + 0.4298f * x2 + 0.1191f * x - 0.00232f;
}
inline float3 toDisplay(float3 x) {
  const float3x3 B = float3x3(float3(1.19687900512017f, -0.0528968517574562f, -0.0529716355144438f),
                              float3(-0.0980208811401368f, 1.15190312990417f, -0.0980434501171241f),
                              float3(-0.0990297440797205f, -0.0989611768448433f, 1.15107367264116f));
  return B * x;
}
inline float3 look(float3 x, constant PostU& P) {
  x = pow(max(x, 0.0f), P.contrast);
  float l = lum(x);
  return max(l + (x - l) * P.saturation, 0.0f);
}
kernel void finish(texture2d<float> in [[texture(0)]], texture2d<float> bloom [[texture(1)]],
                   texture2d<float, access::write> out [[texture(2)]], texture2d<float> words [[texture(3)]],
                   constant PostU& P [[buffer(0)]], uint2 id [[thread_position_in_grid]]) {
  float2 uv = (float2(id) + 0.5f) / float2(out.get_width(), out.get_height());
  float2 px = 1.0f / float2(in.get_width(), in.get_height());
  float3 c = in.sample(smpClamp, uv, level(0)).rgb;
  if (P.sharpen > 0) {
    float3 b = (in.sample(smpClamp, uv + float2(px.x, 0), level(0)).rgb +
                in.sample(smpClamp, uv - float2(px.x, 0), level(0)).rgb +
                in.sample(smpClamp, uv + float2(0, px.y), level(0)).rgb +
                in.sample(smpClamp, uv - float2(0, px.y), level(0)).rgb) /
               4;
    float l = lum(c), lb = lum(b);
    c *= clamp((l + (l - lb) * P.sharpen) / max(l, 1e-5f), 0.6f, 1.6f);
  }
  if (any(isnan(c))) c = 0;
  c = mix(c, bloom.sample(smpClamp, uv, level(0)).rgb, P.bloom);
  float2 q = (uv - 0.5f) * float2(float(P.w) / P.h, 1);
  c *= mix(1.0f, 1 / sq(1 + dot(q, q) * 0.9f), P.vignette);
  c *= P.exposure * P.balance * float3(1 + P.warmth, 1, 1 - P.warmth);
  // bright glass keeps its colour, as it does for the eye
  float m = max3(c.x, c.y, c.z);
  if (m > P.shoulder) c *= (P.shoulder * (1 + log(m / P.shoulder) * 0.55f)) / m;
  c = saturate(toDisplay(look(filmic(c), P)));
  if (P.words > 0) {
    const int2 q = int2(id) - P.wordsAt;
    if (all(q >= 0) && q.x < int(words.get_width()) && q.y < int(words.get_height())) {
      const float4 w = words.read(uint2(q)) * P.words;
      c = c * (1 - w.a) + w.rgb;
    }
  }
  uint h = hash(id.x + hash(id.y + hash(P.frame)));
  float g = (float(h & 0xffff) - float(h >> 16)) / 65535.0f;
  c += g * P.grain * (0.35f + 0.65f * (1 - saturate(lum(c)))) + g * (0.5f / 255);
  out.write(float4(saturate(c) * P.fade, 1), id);
}
