// The hill, the town that lives below the building, its wall, fields, trees and a river.
#include "plan.h"
using namespace plan;

static float vn(float x, float z, uint32_t s) {
  int i = (int)floorf(x), j = (int)floorf(z);
  float u = x - i, v = z - j;
  u = u * u * (3 - 2 * u);
  v = v * v * (3 - 2 * v);
  auto h = [&](int a, int b) {
    return (hash32((uint32_t)a * 73856093u ^ (uint32_t)b * 19349663u ^ s) & 0xffff) / 65535.0f;
  };
  return mix(mix(h(i, j), h(i + 1, j), u), mix(h(i, j + 1), h(i + 1, j + 1), u), v);
}
static float fbm(float x, float z, uint32_t s) {
  float a = 0, k = .5f;
  for (int i = 0; i < 5; i++) {
    a += k * vn(x, z, s + i);
    x = x * 2.03f + 7.1f;
    z = z * 2.03f + 3.7f;
    k *= .5f;
  }
  return a;
}
static const float HX0 = -78, HX1 = 50, HZ = 34;  // the level ground round the building
static float outside(float x, float z) {
  float a = std::max({HX0 - x, x - HX1, 0.f}), b = std::max(fabsf(z) - HZ, 0.f);
  return sqrtf(a * a + b * b);
}
static float river(float x) { return 560 + 120 * sinf(x / 420 + .6f) + 40 * sinf(x / 130); }
float groundAt(float x, float z) {
  float d = outside(x, z);
  if (d < .01f) return -.14f;
  float y = -.14f - 38 * smooth(14, 380, d) + (fbm(x / 90, z / 90, 5) - .5f) * 9 * smooth(30, 260, d) +
            (fbm(x / 420, z / 420, 9) - .45f) * 70 * smooth(420, 1500, d) +
            230 * powf(std::max(0.f, fbm(x / 1500, z / 1500, 13) - .30f), 1.25f) * smooth(1100, 3600, d);
  float r = fabsf(z - river(x));
  y = mix(-43.5f, y, smooth(12, 95, r));
  return y;
}
static void quad(Builder& b, f3 a, f3 c, f3 d, f3 e, f3 na, f3 nc, f3 nd, f3 ne) {
  uint32_t i = b.vert(a), j = b.vert(c), k = b.vert(d), l = b.vert(e);
  b.tri(i, j, k, na, nc, nd);
  b.tri(i, k, l, na, nd, ne);
}
static f3 onHill(float d, float a) {  // a: direction, d: distance from the level ground
  float c = cosf(a), s = sinf(a), cx = (HX0 + HX1) / 2, hw = (HX1 - HX0) / 2,
        t = std::min(hw / std::max(fabsf(c), 1e-4f), HZ / std::max(fabsf(s), 1e-4f));
  float x = cx + c * (t + d * 1.0f), z = s * (t + d);
  return v3(x, groundAt(x, z), z);
}
static f3 hillNormal(f3 p) {
  float e = 1.5f;
  return norm(
      v3(groundAt(p.x - e, p.z) - groundAt(p.x + e, p.z), 2 * e, groundAt(p.x, p.z - e) - groundAt(p.x, p.z + e)));
}

static void land(Builder& b) {
  b.kind = K_LAND;
  b.mat = M_GRASS;
  b.tFixed = 0;
  b.box(v3(HX0, -1.2f, -HZ), v3(HX1, -.14f, HZ), 0);
  const int NA = 420, NR = 190;
  std::vector<f3> P((NR + 1) * NA), N((NR + 1) * NA);
  for (int r = 0; r <= NR; r++) {
    float d = 7200 * powf(r / (float)NR, 3.1f);
    for (int a = 0; a < NA; a++) {
      f3 p = onHill(d, a * 2 * PI / NA);
      P[r * NA + a] = p;
      N[r * NA + a] = r ? hillNormal(p) : v3(0, 1, 0);
    }
  }
  for (int r = 0; r < NR; r += 10)
    for (int a = 0; a < NA; a += 30) {
      b.begin();
      for (int i = r; i < std::min(NR, r + 10); i++)
        for (int j = a; j < a + 30; j++) {
          int j1 = (j + 1) % NA;
          int q[4] = {i * NA + j, i * NA + j1, (i + 1) * NA + j1, (i + 1) * NA + j};
          quad(b, P[q[3]], P[q[2]], P[q[1]], P[q[0]], N[q[3]], N[q[2]], N[q[1]], N[q[0]]);
        }
      b.end();
    }
  b.mat = M_WATER;
  for (int i = 0; i < 90; i++) {
    float x0 = -2400 + i * 54, x1 = x0 + 54.5f;
    b.begin();
    f3 u = v3(0, 1, 0);
    quad(b, v3(x0, -41.2f, river(x0) + 40), v3(x1, -41.2f, river(x1) + 40), v3(x1, -41.2f, river(x1) - 40),
         v3(x0, -41.2f, river(x0) - 40), u, u, u, u);
    b.end();
  }
}
static void paving(Builder& b) {
  b.kind = K_LAND;
  b.mat = M_PAVE;
  b.sched(.86f, .93f, -1, 0);
  auto field = [&](float X0, float X1, float Z0, float Z1, const std::function<bool(float, float)>& keep) {
    const float L = 1.4f, W = 1.1f;
    int nz = (int)lroundf((Z1 - Z0) / W);
    for (int j = 0; j < nz; j++)
      for (float x = X0 - (j & 1 ? L / 2 : 0); x < X1; x += L) {
        float a = std::max(x, X0), c = std::min(x + L, X1), z = Z0 + j * W;
        if (c - a < .12f || !keep((a + c) / 2, z + W / 2)) continue;
        float e = .015f, lift = b.rnd(-.008f, .008f);
        f3 q[8];
        b.tFixed = .87f + .05f * b.rnd();
        for (int k = 0; k < 8; k++) {
          float px = k & 1 ? c - e : a + e, pz = z + (k & 4 ? W - e : e);
          q[k] = v3(px, (px < HX0 ? groundAt(px, pz) + .14f : 0) + (k & 2 ? .055f + lift : -.34f), pz);
        }
        b.hexa(q, .012f);
      }
  };
  // the square before the west doors
  field(HX0 - 34, -66, -33, 33, [](float, float) { return true; });
  // a walk along both sides
  for (int e = -1; e <= 1; e += 2)
    field(-66, 41, e > 0 ? 24.2f : -28.6f, e > 0 ? 28.6f : -24.2f, [](float, float) { return true; });
  // kerbs and steps
  b.tFixed = .925f;
  for (int e = -1; e <= 1; e += 2)
    for (int k = 0; k < 24; k++) {
      float x = HX0 - 34 + k * 2.0f;
      if (x > -66) break;
      float g0 = x < HX0 ? groundAt(x, e * 33.f) + .14f : 0, g1 = x + 2 < HX0 ? groundAt(x + 2, e * 33.f) + .14f : 0;
      f3 q[8];
      for (int i = 0; i < 8; i++)
        q[i] = v3(x + (i & 1 ? 1.98f : .02f), (i & 1 ? g1 : g0) + (i & 2 ? .16f : -.5f),
                  e * 33.f + (i & 4 ? .30f : -.05f));
      b.hexa(q, .02f);
    }
  for (int k = 0; k < 33; k++) {
    float z = -33 + k * 2.0f, g = groundAt(HX0 - 34, z) + .14f;
    b.box(v3(HX0 - 34.3f, g - .5f, z + .02f), v3(HX0 - 33.95f, g + .16f, z + 1.98f), .02f);
  }
  // stone posts along the square
  for (int e = -1; e <= 1; e += 2)
    for (int k = 0; k < 9; k++) {
      float x = HX0 - 31 + k * 4.6f, y = x < HX0 ? groundAt(x, e * 31.6f) + .14f : 0;
      b.lathe(v3(x, y, e * 31.6f),
              {v2(.26f, 0), v2(.26f, .12f), v2(.18f, .2f), v2(.16f, .85f), v2(.20f, .92f), v2(.12f, 1.06f),
               v2(.02f, 1.10f)},
              10);
    }
}

static void beam(Builder& b, f3 a, f3 c, f3 out, float w, float d) {
  f3 t = norm(c - a), s = norm(simd_cross(out, t)), q[8];
  for (int k = 0; k < 8; k++) q[k] = (k & 1 ? c : a) + s * (k & 2 ? w / 2 : -w / 2) + out * (k & 4 ? d : -.05f);
  b.hexa(q, 0);
}
static void house(Builder& b, f3 at, f3 face, float w, float d, int floors) {
  // timber frame, upper floors that lean out, steep tiled roof
  Xf f = frameAt(at, simd_cross(v3(0, 1, 0), face), face);
  b.push(f);
  b.kind = K_TOWN;
  b.tint = (int)(b.rnd() * 255);
  float lo = 0;
  for (int k = 0; k < 4; k++) {
    f3 p = f.pt(v3(k & 1 ? w / 2 : -w / 2, 0, k & 2 ? 0 : -d));
    lo = std::min(lo, groundAt(p.x, p.z) - at.y);
  }
  float y = 0;
  b.mat = M_STONE_OUT;
  b.box(v3(-w / 2 - .06f, lo - .5f, -d - .06f), v3(w / 2 + .06f, .55f, .06f), 0);
  y = .55f;
  bool stoneBase = b.rnd() < .35f;
  float z1 = 0;
  const float fh = 2.65f;
  bool gableFront = b.rnd() < .55f;
  for (int k = 0; k < floors; k++) {
    if (k) z1 += .34f;
    b.mat = k == 0 && stoneBase ? M_STONE_OUT : M_PLASTER;
    b.box(v3(-w / 2, y, -d), v3(w / 2, y + fh, z1), 0);
    b.mat = M_OAK;
    beam(b, v3(-w / 2 - .06f, y + .1f, z1), v3(w / 2 + .06f, y + .1f, z1), v3(0, 0, 1), .20f, .07f);
    if (!(k == 0 && stoneBase)) {
      int n = std::max(3, (int)lroundf(w / 1.25f));
      for (int i = 0; i <= n; i++) {
        float x = -w / 2 + .08f + (w - .16f) * i / n;
        beam(b, v3(x, y, z1), v3(x, y + fh, z1), v3(0, 0, 1), .15f, .05f);
        if (i < n && ((i + k) % 3 == 0))
          beam(b, v3(x, y + (i & 1 ? .2f : fh), z1), v3(x + (w - .16f) / n, y + (i & 1 ? fh : .2f), z1), v3(0, 0, 1),
               .13f, .045f);
      }
      for (int e = -1; e <= 1; e += 2) {
        int m = std::max(3, (int)lroundf(d / 1.8f));
        for (int i = 0; i <= m; i++)
          beam(b, v3(e * w / 2, y, -d + (d + z1) * i / m), v3(e * w / 2, y + fh, -d + (d + z1) * i / m),
               v3((float)e, 0, 0), .15f, .05f);
        beam(b, v3(e * w / 2, y + .1f, -d), v3(e * w / 2, y + .1f, z1), v3((float)e, 0, 0), .18f, .06f);
      }
    }
    int nw = std::max(1, (int)(w / 2.3f));
    for (int i = 0; i < nw; i++) {
      float x = w * ((i + .5f) / nw - .5f);
      if (k == 0 && i == 0) {
        b.mat = M_WOOD;
        b.box(v3(x - .48f, y - .5f, z1 - .1f), v3(x + .48f, y + 1.65f, z1 + .04f), 0);
        continue;
      }
      b.mat = b.rnd() < .5f ? M_LAMP : M_IRON;
      b.box(v3(x - .36f, y + 1.0f, z1 - .1f), v3(x + .36f, y + 2.05f, z1 + .02f), 0);
      b.mat = M_OAK;
      beam(b, v3(x - .42f, y + .95f, z1), v3(x + .42f, y + .95f, z1), v3(0, 0, 1), .09f, .08f);
      beam(b, v3(x, y + 1.0f, z1), v3(x, y + 2.05f, z1), v3(0, 0, 1), .05f, .05f);
    }
    for (int e = -1; e <= 1; e += 2)
      for (int i = 0; i < 2; i++) {
        if (b.rnd() < .25f || (k == 0 && b.rnd() < .5f)) continue;
        float z = -d + (d + z1) * (i ? .72f : .30f), x = e * w / 2;
        b.mat = b.rnd() < .45f ? M_LAMP : M_IRON;
        b.box(v3(std::min(x, x + e * .02f) - .01f, y + 1.0f, z - .34f),
              v3(std::max(x, x + e * .02f) + .01f, y + 1.95f, z + .34f), 0);
        b.mat = M_OAK;
        beam(b, v3(x, y + .96f, z - .42f), v3(x, y + .96f, z + .42f), v3((float)e, 0, 0), .10f, .09f);
        if (b.rnd() < .6f)
          for (int g = -1; g <= 1; g += 2)
            b.box(v3(x + (e > 0 ? .01f : -.06f), y + .98f, z + g * .56f - .19f),
                  v3(x + (e > 0 ? .06f : -.01f), y + 1.97f, z + g * .56f + .19f), 0);
      }
    y += fh;
  }
  float ov = .42f, pitch = b.rnd(1.10f, 1.45f);
  b.mat = M_PLASTER;
  int kt = M_TILE;
  auto roof = [&](bool front) {
    float half = (front ? w : d + z1) / 2, rise = half * pitch, len0 = front ? -d - ov : -w / 2 - ov,
          len1 = front ? z1 + ov : w / 2 + ov, mid = front ? 0 : (z1 - d) / 2;
    auto P = [&](float u, float v, float h) { return front ? v3(mid + u, h, v) : v3(v, h, mid + u); };
    b.begin();
    f3 n = front ? v3(0, 0, 1) : v3(1, 0, 0);
    for (int e = 0; e < 2; e++) {
      float v = e ? len1 - ov : len0 + ov;
      f3 m = e ? n : -n;
      uint32_t i = b.vert(P(-half, v, y)), j = b.vert(P(half, v, y)), k = b.vert(P(0, v, y + rise));
      if ((e == 1) == front) b.tri(i, j, k, m, m, m);
      else b.tri(j, i, k, m, m, m);
    }
    b.end();
    b.mat = kt;
    int rows = std::max(4, (int)(sqrtf(half * half + rise * rise) / .62f)),
        cols = std::max(3, (int)((len1 - len0) / 1.6f));
    float ex = ov / half;
    for (int e = -1; e <= 1; e += 2)
      for (int r = 0; r < rows; r++)
        for (int c = 0; c < cols; c++) {
          float s0 = -ex + (1 + ex) * r / rows, s1 = -ex + (1 + ex) * (r + 1) / rows,
                v0 = mix(len0, len1, c / (float)cols), v1 = mix(len0, len1, (c + 1) / (float)cols);
          f3 q[8];
          for (int k = 0; k < 8; k++) {
            float s = k & 2 ? s1 : s0, th = k & 4 ? .10f + (k & 2 ? 0 : .05f) : 0;
            q[k] = P(e * half * (1 - s), k & 1 ? v1 : v0, y + rise * s + th);
          }
          b.hexa(q, 0);
        }
    b.mat = M_OAK;
    for (int g = 0; g < 2; g++) {
      float v = g ? len1 - ov : len0 + ov;
      f3 m = g ? n : -n;
      for (int e = -1; e <= 1; e += 2) {
        beam(b, P(e * half, v, y), P(0, v, y + rise), m, .18f, .10f);
        beam(b, P(e * half * .40f, v, y), P(e * half * .40f, v, y + rise * .58f), m, .14f, .05f);
      }
      beam(b, P(-half, v, y + .08f), P(half, v, y + .08f), m, .18f, .07f);
      beam(b, P(-half * .56f, v, y + rise * .42f), P(half * .56f, v, y + rise * .42f), m, .14f, .05f);
      b.mat = b.rnd() < .5f ? M_LAMP : M_IRON;
      f3 a = P(-.28f, v, y + rise * .12f), c = P(.28f, v, y + rise * .12f + .75f);
      b.box(simd_min(a, c) - simd_abs(m) * .02f, simd_max(a, c) + simd_abs(m) * .02f, 0);
      b.mat = M_OAK;
    }
    return rise;
  };
  float rise = roof(gableFront);
  b.mat = M_STONE_OUT;
  float cxx = b.rnd() < .5f ? -w * .30f : w * .30f;
  b.box(v3(cxx - .35f, y, -d * .7f), v3(cxx + .35f, y + rise + .9f, -d * .7f + .6f), 0);
  b.box(v3(cxx - .43f, y + rise + .72f, -d * .7f - .08f), v3(cxx + .43f, y + rise + .84f, -d * .7f + .68f), 0);
  b.pop();
  b.tint = -1;
}

static const Mesh& treeMesh(int k) {  // trunk and clouds of leaves
  static Mesh M[4];
  static bool done = [] {
    for (int k = 0; k < 4; k++) {
      uint32_t s = 77 + k * 1337;
      auto R = [&] {
        s = hash32(s + 0x9e3779b9u);
        return (s >> 8) / 16777216.0f;
      };
      Mesh& m = M[k];
      std::vector<f3> c;
      std::vector<float> r;
      for (int i = 0; i < 34 + 4 * k; i++) {
        float y = .30f + .66f * R(), h = (y - .30f) / .66f,
              wide = .30f * sqrtf(std::max(0.f, sinf(PI * powf(h * .92f + .06f, .75f)))) * (.85f + .3f * R()),
              a = i * 2.39996f + R(), q = wide * sqrtf(.25f + .75f * R());
        c.push_back(v3(cosf(a) * q, y, sinf(a) * q));
        r.push_back(.055f + .055f * R());
      }
      for (size_t i = 0; i < c.size(); i++) {
        int n = (int)(9500 * r[i] * r[i] * 4);
        f3 heart = v3(0, .55f, 0);
        for (int j = 0; j < n; j++) {
          float z = 1 - 2 * R(), a = 2 * PI * R(), t = sqrtf(1 - z * z);
          f3 d = v3(t * cosf(a), z, t * sinf(a)), p = c[i] + d * r[i] * v3(1.2f, .8f, 1.2f) * (.45f + .75f * R()),
             u = norm(simd_cross(d, v3(R() - .5f, R() - .5f, R() - .5f))),
             w = norm(simd_cross(u, d) + d * (R() - .5f) * 1.6f);
          float h = .0085f + .0080f * R();
          f3 n0 = norm(norm(p - heart) * .8f + d * .5f + v3(0, .35f, 0));
          uint32_t b0 = (uint32_t)m.p.size();
          m.p.insert(m.p.end(), {p - u * h, p + w * h * 1.5f, p + u * h, p - w * h * 1.5f});
          for (int q = 0; q < 4; q++) m.n.push_back(n0);
          m.i.insert(m.i.end(), {b0, b0 + 1, b0 + 2, b0, b0 + 2, b0 + 3});
        }
      }
    }
    return true;
  }();
  (void)done;
  return M[k & 3];
}
static void tree(Builder& b, f3 at, float h, int k) {
  b.kind = K_LAND;
  b.mat = M_OAK;
  f3 lean = v3(b.rnd(-.05f, .05f), 0, b.rnd(-.05f, .05f)) * h;
  b.begin();
  b.tube({at - v3(0, .4f, 0), at + v3(0, h * .25f, 0) + lean * .4f, at + v3(0, h * .62f, 0) + lean},
         {v2(h * .030f, h * .030f), v2(h * .021f, h * .021f), v2(h * .007f, h * .007f)}, 7, v3(1, 0, 0));
  for (int i = 0; i < 4; i++) {
    float a = i * 1.7f + k;
    f3 s = at + v3(0, h * (.28f + .06f * i), 0) + lean * .5f;
    b.tube({s, s + v3(cosf(a) * h * .10f, h * .10f, sinf(a) * h * .10f),
            s + v3(cosf(a) * h * .20f, h * .24f, sinf(a) * h * .20f)},
           {v2(h * .012f, h * .012f), v2(h * .008f, h * .008f), v2(h * .003f, h * .003f)}, 5, v3(0, 1, 0));
  }
  b.end();
  b.mat = M_LEAF;
  b.begin();
  Xf x = Xf::turn(b.rnd(0, 6.28f));
  x.o = at + lean * .7f;
  b.mesh(treeMesh(k), x.then(Xf::scale(h)));
  b.end();
}

void site(Jobs& J) {
  J.add("site", land);
  J.add("site", paving);
  const int SECT = 12;
  for (int s = 0; s < SECT; s++)
    J.add("site", [=](Builder& b) {
      float a0 = 2 * PI * s / SECT, a1 = 2 * PI * (s + 1) / SECT;
      static const float LANE[] = {.18f, .92f, 1.55f, 2.35f, 3.14f, 3.93f, 4.62f, 5.35f, 5.98f};
      for (int ring = 0; ring < 15; ring++) {
        int row = ring % 2;
        float dist = 17 + (ring / 2) * 31 + (row ? 16.5f : 0) + 4 * vn(ring * 3.1f, s * 1.7f, 3);
        float a = a0;
        while (a < a1) {
          f3 p = onHill(dist, a), q = onHill(dist, a + .01f), out = norm(v3(q.z - p.z, 0, -(q.x - p.x)));
          if (simd_dot(out, p - v3(-14, 0, 0)) < 0) out = -out;
          float per = simd_distance(p, q) / .01f, w = b.rnd(5.2f, 8.4f),
                gap = b.rnd() < .16f ? b.rnd(3, 9) : b.rnd(.02f, .5f);
          float mid = a + w / 2 / per;
          a += (w + gap) / per;
          bool lane = false;
          for (float L : LANE)
            if (fabsf(remainderf(mid - L, 2 * PI)) * per < 4.2f + w / 2) lane = true;
          // the square before the west doors stays open
          float da = fabsf(remainderf(mid - PI, 2 * PI));
          if (dist < 62 && da < .85f) lane = true;
          float keep = 1 - smooth(120, 262, dist) * .55f;
          if (lane || b.rnd() > keep) {
            if (!lane && b.rnd() < .4f) {
              f3 c = onHill(dist, mid);
              b.tFixed = 0;
              tree(b, c, b.rnd(7, 12), (int)(b.rnd() * 4));
            }
            continue;
          }
          f3 c = onHill(dist, mid);
          f3 e = onHill(dist, mid + .01f);
          out = norm(v3(e.z - c.z, 0, -(e.x - c.x)));
          if (simd_dot(out, c - v3(-14, 0, 0)) < 0) out = -out;
          f3 face = row ? out : -out;
          float dp = b.rnd(8, 11);
          b.tFixed = b.rnd() < .38f ? 0 : clampf(.04f + .80f * b.rnd() * (.4f + .6f * dist / 260), 0, .93f);
          house(b, c + face * dp * .5f, face, w, dp, b.rnd() < .55f ? 2 : 3);
          b.tFixed = -1;
        }
      }
      // Town wall with round towers
      b.kind = K_TOWN;
      b.mat = M_STONE_OUT;
      b.tFixed = 0;
      const float DW = 268;
      int n = 18;
      for (int i = 0; i < n; i++) {
        float u = mix(a0, a1, i / (float)n), v = mix(a0, a1, (i + 1) / (float)n);
        f3 p = onHill(DW, u), q = onHill(DW, v), d = norm(v3(q.x - p.x, 0, q.z - p.z)), o = v3(d.z, 0, -d.x);
        float top = std::max(p.y, q.y) + 7.2f;
        f3 h[8];
        for (int k = 0; k < 8; k++) {
          f3 c = k & 1 ? q : p;
          h[k] = v3(c.x, k & 2 ? top : std::min(p.y, q.y) - 2, c.z) + o * (k & 4 ? .9f : -.9f);
        }
        b.hexa(h, .02f);
        float L = simd_distance(p, q);
        int m = std::max(2, (int)(L / 2.1f));
        for (int k = 0; k < m; k++) {
          f3 c = mix(p, q, (k + .5f) / m), g[8];
          for (int z = 0; z < 8; z++)
            g[z] = v3(c.x, top + (z & 2 ? 1.15f : -.05f), c.z) + d * (z & 1 ? .62f : -.62f) + o * (z & 4 ? .95f : .45f);
          b.hexa(g, .01f);
        }
        if (i % 9 == 0) {
          float r = 4.3f, y1 = top + 4.2f;
          f3 c = p;
          b.lathe(
              v3(c.x, 0, c.z),
              {v2(r * 1.06f, c.y - 3), v2(r, c.y + 2), v2(r, y1), v2(r * 1.10f, y1 + .3f), v2(r * 1.10f, y1 + 1.4f)},
              20);
          b.mat = M_TILE;
          b.lathe(v3(c.x, 0, c.z), {v2(r * 1.22f, y1 + 1.3f), v2(r * .60f, y1 + 6.2f), v2(.05f, y1 + 10.6f)}, 20);
          b.mat = M_STONE_OUT;
        }
      }
    });
  for (int s = 0; s < 6; s++)
    J.add("site", [=](Builder& b) {
      b.tFixed = 0;
      for (int i = 0; i < 95; i++) {
        float a = 2 * PI * (s + b.rnd()) / 6, d = 285 + 900 * powf(b.rnd(), 1.7f);
        f3 c = onHill(d, a);
        if (vn(c.x / 110, c.z / 110, 41) < .36f || fabsf(c.z - river(c.x)) < 45) continue;
        int n = 1 + (int)(b.rnd() * 4);
        for (int k = 0; k < n; k++) {
          float x = c.x + b.rnd(-14, 14), z = c.z + b.rnd(-14, 14);
          tree(b, v3(x, groundAt(x, z), z), b.rnd(8, 16), (int)(b.rnd() * 4));
        }
      }
      static const f2 NEAR[] = {{-30, 31.5f}, {-14, 32.5f}, {27, 31},      {38, 27},   {47, 14},  {48, -12},
                                {38, -27},    {26, -31},    {-16, -32.5f}, {-33, -31}, {-48, 32}, {-50, -32}};
      for (int k = 0; k < 2; k++) {
        f2 p = NEAR[s * 2 + k];
        tree(b, v3(p.x, -.14f, p.y), b.rnd(9, 13), s + k);
      }
    });
}
