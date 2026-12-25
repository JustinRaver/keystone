// Sound travels like light, only slower: rays leave the source, bounce through the real geometry, and at every bounce
// the listener collects what is scattered towards them.
#include "common.metal"
#define SND_BANDS 8
#define SND_BINS 14000  // one millisecond each
struct SoundU {
  packed_float3 src;
  float narrow;
  packed_float3 ear;
  uint at;
  packed_float3 left;
  uint steps;
  packed_float3 face;
  float pad;
};
// a ray between two calls. path < 0: it has ended
struct Way {
  packed_float3 o;
  float path;
  packed_float3 d;
  float E[SND_BANDS];
};
constant float ALPHA[7][SND_BANDS] = {  // share of energy a surface keeps: 63, 125, 250, 500, 1k, 2k, 4k, 8k Hz
    {.020f, .020f, .025f, .030f, .036f, .042f, .050f, .060f},   // dressed limestone and plastered vaults
    {.012f, .012f, .015f, .018f, .020f, .022f, .025f, .030f},   // polished floor
    {.320f, .280f, .190f, .110f, .070f, .050f, .040f, .040f},   // leaded glass: thin, it gives way to the bass
    {.180f, .160f, .130f, .100f, .080f, .070f, .070f, .080f},   // timber
    {.080f, .150f, .300f, .480f, .620f, .680f, .700f, .700f},   // cloth and people
    {.040f, .040f, .040f, .050f, .050f, .060f, .070f, .080f},   // metal, pipes
    {.150f, .250f, .350f, .450f, .550f, .600f, .650f, .700f}};  // earth, grass, leaves
// energy lost per metre, 15 degrees, 60 % humidity
constant float AIR[SND_BANDS] = {.00002f, .0001f, .0002f, .0005f, .0011f, .0023f, .0066f, .0220f};
inline int soundClass(uint m) {
  switch (m) {
    case 3:
    case 4:
    case 18: return 1;
    case 9: return 2;
    case 6:
    case 21:
    case 22: return 3;
    case 16:
    case 17: return 4;
    case 5:
    case 7:
    case 8:
    case 15: return 5;
    case 10:
    case 11:
    case 19: return 6;
    default: return 0;
  }
}

kernel void soundRays(uint id [[thread_position_in_grid]], constant SoundU& Q [[buffer(0)]],
                      instance_acceleration_structure as [[buffer(1)]], const device GpuWindow* wins [[buffer(2)]],
                      device atomic<float>* hist [[buffer(3)]], device Way* way [[buffer(4)]]) {
  Rng r = seedRng(uint2(id, Q.at + 1), 41);
  const float3 src = float3(Q.src), ear = float3(Q.ear), left = float3(Q.left);
  const float C = 343, EAR = 1.6f;
  device Way& W = way[id];
  float3 o = src, d;
  float path = 0, E[SND_BANDS];
  if (Q.at == 0) {
    float z = 1 - 2 * rnd(r), a = 2 * PI * rnd(r), s = sqrt(1 - z * z);
    d = float3(s * cos(a), z, s * sin(a));
    if (dot(d, float3(Q.face)) < 0 && rnd(r) < Q.narrow) d = -d;
    for (int b = 0; b < SND_BANDS; b++) E[b] = 1;
  } else {
    path = W.path;
    if (path < 0) return;
    o = float3(W.o);
    d = float3(W.d);
    for (int b = 0; b < SND_BANDS; b++) E[b] = W.E[b];
  }
  W.path = -1;
  // the straight path is free
  if (id == 0 && Q.at == 0) {
    Tracer it;
    it.assume_geometry_type(geometry_type::triangle);
    it.force_opacity(forced_opacity::opaque);
    it.accept_any_intersection(true);
    ray q;
    q.origin = src;
    q.max_distance = distance(src, ear);
    q.direction = (ear - src) / q.max_distance;
    q.min_distance = 0.4f;
    q.max_distance -= 0.1f;
    if (it.intersect(q, as, MASK_SOLID).type == intersection_type::none)
      atomic_store_explicit(hist + SND_BINS * SND_BANDS * 2, 1.0f, memory_order_relaxed);
  }
  for (uint i = Q.at; i < Q.at + Q.steps; i++) {
    Tracer it;
    it.assume_geometry_type(geometry_type::triangle);
    it.force_opacity(forced_opacity::opaque);
    ray q;
    q.origin = o;
    q.direction = d;
    q.min_distance = 2e-3f;
    q.max_distance = 3000;
    auto h = it.intersect(q, as, MASK_SOLID | MASK_GLASS);
    float t = h.type == intersection_type::none ? 3000 : h.distance;
    // mirror part: the ray itself passes close to the listener
    if (i) {
      float3 w = ear - o;
      float k = dot(w, d);
      if (k > 0 && k < t) {
        float miss = length_squared(w - d * k);
        if (miss < EAR * EAR) {
          float dist = path + k;
          int bin = int(dist / C * 1000);
          if (bin < SND_BINS) {
            float g = 1 / (PI * EAR * EAR) * 0.45f, side = dot(-d, left);
            for (int b = 0; b < SND_BANDS; b++) {
              float e = E[b] * g * exp(-AIR[b] * dist);
              atomic_fetch_add_explicit(hist + (bin * SND_BANDS + b) * 2, e * (0.5f - 0.40f * side),
                                        memory_order_relaxed);
              atomic_fetch_add_explicit(hist + (bin * SND_BANDS + b) * 2 + 1, e * (0.5f + 0.40f * side),
                                        memory_order_relaxed);
            }
          }
        }
      }
    }
    if (h.type == intersection_type::none) return;  // out into the open
    const device GpuPrim& P = *(const device GpuPrim*)h.primitive_data;
    uint mat = P.meta & 255;
    float3 p = o + d * t;
    path += t;
    // no glass yet: a hole
    if (mat == 9 && wins[P.meta >> 8].on < 0.5f) {
      o = p + d * 2e-3f;
      continue;
    }
    float3 n = octDecode(P.n0) + octDecode(P.n1) + octDecode(P.n2);
    n = normalize(n);
    if (dot(n, d) > 0) n = -n;
    int k = soundClass(mat);
    float most = 0;
    for (int b = 0; b < SND_BANDS; b++) {
      E[b] *= 1 - ALPHA[k][b];
      most = max(most, E[b] * exp(-AIR[b] * path));
    }
    if (most < 1e-7f) return;
    const float rough = 0.55f;  // mouldings and ribs scatter about half of the sound
    float3 w = ear - p;
    float dist = length(w);
    w /= dist;
    float c = dot(n, w);
    if (c > 0) {
      Tracer sh;
      sh.assume_geometry_type(geometry_type::triangle);
      sh.force_opacity(forced_opacity::opaque);
      sh.accept_any_intersection(true);
      ray e;
      e.origin = p + n * 2e-3f;
      e.direction = w;
      e.min_distance = 0;
      e.max_distance = dist;
      if (sh.intersect(e, as, MASK_SOLID).type == intersection_type::none) {
        float total = path + dist;
        int bin = int((total / C) * 1000 + rnd(r));
        if (bin < SND_BINS) {
          float g = rough * c / (PI * max(dist * dist, 1.0f)), side = dot(w, left);
          for (int b = 0; b < SND_BANDS; b++) {
            float v = E[b] * g * exp(-AIR[b] * total);
            atomic_fetch_add_explicit(hist + (bin * SND_BANDS + b) * 2, v * (0.5f - 0.40f * side),
                                      memory_order_relaxed);
            atomic_fetch_add_explicit(hist + (bin * SND_BANDS + b) * 2 + 1, v * (0.5f + 0.40f * side),
                                      memory_order_relaxed);
          }
        }
      }
    }
    d = rnd(r) < rough ? cosineDir(n, rnd2(r)) : reflect(d, n);
    o = p + n * 2e-3f;
  }
  W.o = o;
  W.d = d;
  W.path = path;
  for (int b = 0; b < SND_BANDS; b++) W.E[b] = E[b];
}

// Rays for the app: the floor under the feet, walls beside them, the stone under the pointer
kernel void feel(uint id [[thread_position_in_grid]], device Feeler* q [[buffer(0)]],
                 instance_acceleration_structure as [[buffer(1)]]) {
  Tracer it;
  it.assume_geometry_type(geometry_type::triangle);
  it.force_opacity(forced_opacity::opaque);
  ray r;
  r.origin = float3(q[id].o);
  r.direction = float3(q[id].d);
  r.min_distance = 0;
  r.max_distance = q[id].most;
  auto h = it.intersect(r, as, q[id].mask);
  bool none = h.type == intersection_type::none;
  q[id].hit = none ? -1 : h.distance;
  q[id].moves = !none && h.user_instance_id >= INST_DYN;
  if (q[id].moves) q[id].stone = (((const device GpuPrim*)h.primitive_data)->meta >> 8) + h.user_instance_id - INST_DYN;
}
