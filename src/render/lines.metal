// The forces in the masonry as glowing curves. Each curve is a ribbon that faces the camera; brightness adds up where
// many forces meet.
#include "common.metal"
struct LineV {
  float4 at [[position]];
  float x;
  float3 light;
};
inline float3 forceColour(float kN) {  // weak forces are blue, strong ones gold
  float x = saturate(log(max(kN, 1.0f)) / log(2500.0f));
  const float3 c[5] = {float3(.020f, .13f, .50f), float3(.055f, .34f, .62f), float3(.80f, .27f, .055f),
                       float3(1.0f, .47f, .10f), float3(1.0f, .72f, .33f)};
  float s = x * 4;
  int i = min(3, int(s));
  return mix(c[i], c[i + 1], smoothstep(0.0f, 1.0f, s - i));
}
vertex LineV lineVertex(uint vid [[vertex_id]], uint iid [[instance_id]], const device GpuStrut* strut [[buffer(0)]],
                        constant LineU& Q [[buffer(1)]]) {
  const device GpuStrut& s = strut[iid];
  float3 a = float3(s.p), b = float3(s.q), da = octDecode(s.dp), db = octDecode(s.dq);
  float len = length(b - a);
  if (dot(da, b - a) < 0) da = -da;
  if (dot(db, b - a) < 0) db = -db;
  float t = float(vid / 2) / Q.parts, t2 = t * t, t3 = t2 * t;
  float3 ma = da * len, mb = db * len;
  float3 p = a * (2 * t3 - 3 * t2 + 1) + ma * (t3 - 2 * t2 + t) + b * (3 * t2 - 2 * t3) + mb * (t3 - t2),
         g = a * (6 * t2 - 6 * t) + ma * (3 * t2 - 4 * t + 1) + b * (6 * t - 6 * t2) + mb * (3 * t2 - 2 * t);
  float3 e = p - Q.cam;
  float dist = length(e), least = Q.pixel * dist * 0.75f, r = Q.radius * sqrt(s.push * 0.01f), w = max(r, least);
  float3 side = cross(g, e);
  float sl = length(side);
  side = sl > 1e-9f ? side / sl : float3(0, 1, 0);
  LineV o;
  o.x = (vid & 1) ? 2.4f : -2.4f;
  o.at = Q.viewProj * float4(p + side * (o.x * w), 1);
  float wave = 0.5f + 0.5f * sin((p.y * 0.55f + Q.time * 2.3f) + 0.8f * sin(p.x * 0.31f + p.z * 0.43f));
  wave = wave * wave * wave;
  float shown = smoothstep(Q.front - 1.5f, Q.front + 1.5f, p.y), head = exp(-sq((p.y - Q.front) / 1.8f));
  if (dist < 0.35f) shown = 0;
  o.light =
      forceColour(s.push) * (Q.gain * (r / w) * shown * (0.55f + 0.75f * wave + 2.5f * head) * exp(-dist * Q.haze) *
                             mix(Q.rest, 1.0f, smoothstep(Q.sliceW + 1, Q.sliceW, abs(p.x - Q.sliceX))));
  return o;
}
fragment half4 lineFragment(LineV i [[stage_in]]) {
  float x = i.x;
  return half4(half3(i.light * (exp(-x * x * 1.6f) + 0.06f * exp(-x * x * 0.35f))), 0);
}
