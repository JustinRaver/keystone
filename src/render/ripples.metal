// The sound made visible: points of light that leave the organ with each tone and run along the traced paths of the
// sound, many times slower than the sound itself.
#include "common.metal"
struct RippleV {
  float4 at [[position]];
  float2 x;
  float len;
  float3 light;
  float z [[flat]];
};
struct PathU {
  packed_float3 src;
  float narrow;
  packed_float3 face;
  uint seed;
  uint steps;
};

kernel void ripplePaths(uint id [[thread_position_in_grid]], constant PathU& Q [[buffer(0)]],
                        instance_acceleration_structure as [[buffer(1)]], device GpuHop* hop [[buffer(2)]]) {
  Rng r = seedRng(uint2(id, Q.seed), 57);
  float z = 1 - 2 * rnd(r), a = 2 * PI * rnd(r), s = sqrt(1 - z * z);
  float3 d = float3(s * cos(a), z, s * sin(a)), face = float3(Q.face), o = float3(Q.src);
  if (dot(d, face) < 0 && rnd(r) < Q.narrow) d = -d;
  device GpuHop* H = hop + id * Q.steps;
  H[0].p = o;
  H[0].len = 0;
  float path = 0;
  uint i = 1;
  for (; i < Q.steps; i++) {
    Tracer it;
    it.assume_geometry_type(geometry_type::triangle);
    it.force_opacity(forced_opacity::opaque);
    ray q;
    q.origin = o;
    q.direction = d;
    q.min_distance = 2e-3f;
    q.max_distance = 400;
    auto h = it.intersect(q, as, MASK_SOLID | MASK_GLASS);
    const bool out = h.type == intersection_type::none;
    float t = out ? 400 : h.distance;
    path += t;
    float3 p = o + d * t;
    H[i].p = p;
    H[i].len = path;
    if (out) {
      i++;
      break;
    }
    const device GpuPrim& P = *(const device GpuPrim*)h.primitive_data;
    float3 n = normalize(octDecode(P.n0) + octDecode(P.n1) + octDecode(P.n2));
    if (dot(n, d) > 0) n = -n;
    d = rnd(r) < 0.35f ? cosineDir(n, rnd2(r)) : reflect(d, n);
    o = p + n * 2e-3f;
  }
  // the path ends
  for (; i < Q.steps; i++) {
    H[i].p = o;
    H[i].len = -1;
  }
}

vertex RippleV rippleVertex(uint vid [[vertex_id]], uint iid [[instance_id]], const device GpuHop* hop [[buffer(0)]],
                            constant RippleU& Q [[buffer(1)]]) {
  uint w = iid / Q.per, k = (uint(Q.wave[w].z) + iid % Q.per) % Q.total, h = hash(k * 7 + 3);
  const device GpuHop* H = hop + k * Q.steps;
  RippleV o;
  o.at = float4(2, 2, 2, 1);
  o.x = 0;
  o.len = 1;
  o.light = 0;
  o.z = 0;
  float s = Q.wave[w].x - float(h & 1023) / 1023 * 0.9f, reach = Q.reach * (0.45f + 0.9f * float(h >> 22) / 1023);
  if (s <= 0.05f || s >= reach) return o;
  uint i = 1;
  while (i < Q.steps && H[i].len >= 0 && H[i].len < s) i++;
  if (i == Q.steps || H[i].len < 0) return o;
  float3 a = float3(H[i - 1].p), d = (float3(H[i].p) - a) / max(H[i].len - H[i - 1].len, 1e-4f),
         head = a + d * (s - H[i - 1].len), tail = head - d * min(s - H[i - 1].len, Q.trail);
  float3 e = head - Q.cam;
  float dist = length(e), r = Q.radius, wide = max(r, Q.pixel * dist * 0.9f);
  float3 side = cross(d, e);
  float sl = length(side);
  side = sl > 1e-4f ? side / sl : normalize(cross(d, float3(0.3f, 1, 0.2f)));
  if (dist < 0.4f) return o;
  float3 along = normalize(cross(e, side));
  if (dot(along, d) < 0) along = -along;
  float3 back = tail - head;
  float len = max(0.0f, -dot(back, along)) / wide;
  o.x = float2((vid & 1) ? 2.4f : -2.4f, (vid & 2) ? 2.4f : -(len + 2.4f));
  o.len = len;
  o.at = Q.viewProj * float4(head + side * (o.x.x * wide) + along * (o.x.y * wide), 1);
  o.z = dist;
  const float3 low = float3(1.0f, 0.42f, 0.10f), mid = float3(0.55f, 0.72f, 1.0f), high = float3(0.10f, 0.32f, 1.0f);
  float q = Q.wave[w].w;
  float3 c = q < 0.5f ? mix(low, mid, q * 2) : mix(mid, high, q * 2 - 1);
  float left = 1 - s / reach;
  o.light = c * (Q.gain * Q.wave[w].y * sq(r / wide) * left * sqrt(left) * min(1.0f, 0.12f + s / 9) *
                 (i == 1 ? 2.0f : 1.0f) * smoothstep(0.4f, 2.5f, dist));
  return o;
}
fragment half4 rippleFragment(RippleV i [[stage_in]], constant RippleU& Q [[buffer(1)]],
                              texture2d<float> depth [[texture(0)]]) {
  float z = depth.sample(smpClamp, i.at.xy / float2(Q.w, Q.h), level(0)).r, far = z > 0 ? 0.05f / z : 1e6f,
        own = 0.05f / max(i.at.z, 1e-9f);
  float open = saturate((far - own + 0.12f) / 0.12f);
  if (open <= 0) discard_fragment();
  float y = i.x.y > 0        ? i.x.y
            : i.x.y < -i.len ? i.x.y + i.len
                             : 0,
        tail = i.len > 0 ? saturate(1 + i.x.y / i.len) : 1, d2 = i.x.x * i.x.x + y * y;
  return half4(half3(i.light * (exp(-d2 * 1.7f) * open * (0.15f + 0.85f * tail * tail))), 0);
}
