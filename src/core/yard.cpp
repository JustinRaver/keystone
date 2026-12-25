// Everything that is only there while the work goes on: scaffolds, treadwheel cranes, centring under the vaults, the
// masons' yard.
#include "plan.h"
using namespace plan;

static void pole(Builder& b, f3 a, f3 c, float w) {  // a squared pole between two points
  f3 t = norm(c - a), s = norm(simd_cross(fabsf(t.y) > .9f ? v3(1, 0, 0) : v3(0, 1, 0), t)), u = simd_cross(t, s), q[8];
  for (int k = 0; k < 8; k++) q[k] = (k & 1 ? c : a) + s * (k & 2 ? w : -w) + u * (k & 4 ? w : -w);
  b.hexa(q, 0);
}
// A scaffold along x in the present frame, z outwards; it rises with the wall and is struck from the top down
static void scaffold(Builder& b, float x0, float x1, float z, float y0, float y1,
                     const std::function<float(float)>& tAt, float tOff, bool ladder) {
  const float LIFT = 2.05f, D = 1.45f;
  int n = std::max(1, (int)lroundf((x1 - x0) / 2.45f)), m = std::max(1, (int)((y1 - y0) / LIFT));
  b.kind = K_SCAFFOLD;
  b.mat = M_SCAFFOLD;
  b.tJitter = .006f;
  for (int k = 0; k < m; k++) {
    float a = y0 + k * LIFT, c = a + LIFT;
    b.tFixed = std::max(.004f, tAt(a) - .010f);
    b.tEnd = tOff + .016f * (m - 1 - k) / m;
    for (int i = 0; i <= n; i++) {
      float x = mix(x0, x1, i / (float)n);
      for (int r = 0; r < 2; r++) {
        float g = b.rnd(-.03f, .03f);
        pole(b, v3(x + g, a - .1f, z + r * D), v3(x + g + b.rnd(-.04f, .04f), c + .35f, z + r * D), .055f);
      }
      pole(b, v3(x + .1f, c, z - .75f), v3(x + .1f, c, z + D + .25f), .045f);
      if (i < n) {
        float x2 = mix(x0, x1, (i + 1) / (float)n);
        for (int r = 0; r < 2; r++)
          pole(b, v3(x - .2f, c - .09f, z + r * D + .09f), v3(x2 + .2f, c - .09f, z + r * D + .09f), .042f);
        for (int j = 0; j < 4; j++) {
          float zz = z - .62f + j * .50f;
          if (b.rnd() < .07f) continue;
          b.box(v3(x + b.rnd(-.15f, .05f), c + .045f, zz), v3(x2 + b.rnd(-.05f, .15f), c + .085f, zz + .44f), 0);
        }
        pole(b, v3(x, c + .95f, z + D + .08f), v3(x2, c + .95f, z + D + .08f), .035f);
        if ((i + k) % 3 == 0) pole(b, v3(x, a, z + D + .1f), v3(x2, c, z + D + .1f), .04f);
        if (ladder && i == (k & 1 ? n - 1 : 0)) {
          float lx = (x + x2) / 2;
          for (int e = -1; e <= 1; e += 2)
            pole(b, v3(lx + e * .24f - .5f, a + .08f, z + .75f), v3(lx + e * .24f + .5f, c + .9f, z + .75f), .03f);
          for (int g = 0; g < 9; g++) {
            float q = (g + .5f) / 9;
            pole(b, v3(lx - .26f + mix(-.5f, .5f, q), mix(a + .08f, c + .9f, q), z + .75f),
                 v3(lx + .26f + mix(-.5f, .5f, q), mix(a + .08f, c + .9f, q), z + .75f), .018f);
          }
        }
      }
    }
  }
  b.tEnd = 9;
  b.tFixed = -1;
  b.tJitter = .01f;
}
// The great wheel: men walk inside it, the rope winds round its axle
static void crane(Builder& b, f3 at, float turn, float on, float off, float rope) {
  Xf f = Xf::turn(turn);
  f.o = at;
  b.push(f);
  b.kind = K_SCAFFOLD;
  b.mat = M_SCAFFOLD;
  b.tFixed = on;
  b.tEnd = off;
  b.tJitter = .004f;
  const float R = 2.35f, W = .95f, cy = 2.75f;
  for (int e = -1; e <= 1; e += 2) {
    pole(b, v3(-3.0f, .15f, e * 1.35f), v3(3.0f, .15f, e * 1.35f), .13f);
    pole(b, v3(-1.7f, .2f, e * 1.35f), v3(0, cy + .5f, e * 1.35f), .10f);
    pole(b, v3(1.7f, .2f, e * 1.35f), v3(0, cy + .5f, e * 1.35f), .10f);
    pole(b, v3(0, .2f, e * 1.35f), v3(0, cy + .3f, e * 1.35f), .10f);
  }
  for (int i = -1; i <= 1; i++) pole(b, v3(i * 2.7f, .15f, -1.5f), v3(i * 2.7f, .15f, 1.5f), .11f);
  pole(b, v3(0, cy, -1.7f), v3(0, cy, 1.9f), .14f);
  for (int k = 0; k < 24; k++) {
    float a = k * 2 * PI / 24, c = (k + 1) * 2 * PI / 24;
    auto P = [&](float r, float t, float z) { return v3(cosf(t) * r, cy + sinf(t) * r, z); };
    for (int e = -1; e <= 1; e += 2) {
      f3 q[8];
      for (int i = 0; i < 8; i++) q[i] = P(i & 2 ? R : R - .22f, i & 1 ? c : a, e * W + (i & 4 ? .05f : -.05f));
      b.hexa(q, 0);
      if (k % 3 == 0) pole(b, P(.12f, a, e * W), P(R - .12f, a, e * W), .06f);
    }
    for (int g = 0; g < 2; g++) {
      float t = mix(a, c, .25f + .5f * g);
      f3 q[8];
      for (int i = 0; i < 8; i++) q[i] = P(i & 2 ? R - .01f : R - .06f, t + (i & 1 ? .055f : -.055f), i & 4 ? W : -W);
      b.hexa(q, 0);
    }
  }
  // mast and jib
  f3 foot = v3(2.6f, .2f, 0), top = v3(2.6f, 7.6f, 0), tip = v3(8.6f, 9.8f, 0);
  pole(b, foot, top, .17f);
  pole(b, v3(1.2f, 7.0f, 0), tip, .13f);
  pole(b, v3(2.6f, 4.6f, 0), v3(5.9f, 8.75f, 0), .09f);
  for (int e = -1; e <= 1; e += 2) {
    pole(b, v3(2.6f, 5.4f, 0), v3(.3f, .2f, e * 1.3f), .08f);
    pole(b, v3(2.6f, 5.4f, 0), v3(3.2f, .2f, e * 1.9f), .08f);
  }
  b.mat = M_CLOTH;
  pole(b, v3(0, cy + .14f, 1.62f), v3(1.5f, 7.2f, .2f), .022f);
  pole(b, v3(1.5f, 7.2f, .2f), tip + v3(0, .15f, 0), .022f);
  f3 end = tip - v3(0, rope, 0);
  pole(b, tip, end, .022f);
  for (int e = -1; e <= 1; e += 2) pole(b, end, end + v3(e * .5f, -.75f, 0), .018f);
  b.mat = M_STONE;
  b.box(end + v3(-.62f, -1.35f, -.36f), end + v3(.62f, -.72f, .36f), .02f);
  b.tEnd = 9;
  b.tFixed = -1;
  b.tJitter = .01f;
  b.pop();
}
// Timber arch that carries the ribs until the vault closes
static void centring(Builder& b, float hs, float y0, float rise, float on, float off) {
  Arc2 A(hs, y0, rise);
  b.kind = K_SCAFFOLD;
  b.mat = M_SCAFFOLD;
  b.tFixed = on;
  b.tEnd = off;
  const int N = 7;
  const float in = -.42f;
  auto P = [&](int e, float t, float o, float z) {
    f2 q = A.at(t, o);
    return v3(e * std::max(q.x, 0.f), q.y, z);
  };
  for (float z : {-.16f, .16f}) {
    for (int e = -1; e <= 1; e += 2)
      for (int k = 0; k < N; k++) { pole(b, P(e, k / (float)N, in, z), P(e, (k + 1) / (float)N, in, z), .075f); }
    pole(b, v3(-hs + .5f, y0 + .1f, z), v3(hs - .5f, y0 + .1f, z), .10f);
    f2 m = A.at(.45f, in);
    pole(b, v3(-m.x, m.y, z), v3(m.x, m.y, z), .08f);
    f2 c = A.at(1, in);
    pole(b, v3(0, y0, z), v3(0, c.y, z), .09f);
    for (int e = -1; e <= 1; e += 2) {
      pole(b, v3(0, y0 + .2f, z), v3(e * m.x, m.y, z), .07f);
      f2 q = A.at(.72f, in);
      pole(b, v3(0, m.y, z), v3(e * q.x, q.y, z), .06f);
      f2 r = A.at(.2f, in);
      pole(b, v3(e * hs * .5f, y0 + .1f, z), v3(e * r.x, r.y, z), .06f);
    }
  }
  for (int e = -1; e <= 1; e += 2)
    for (int k = 0; k < 26; k++) {
      float t = (k + .5f) / 26;
      f3 a = P(e, t, in + .12f, -.38f), c = P(e, t, in + .12f, .38f);
      pole(b, a, c, .035f);
    }
  b.tEnd = 9;
  b.tFixed = -1;
}
static void shed(Builder& b, float x, float z, float turn, float w, float d, float on, float off) {
  // the lodge: posts and a boarded roof
  Xf f = Xf::turn(turn);
  f.o = v3(x, groundAt(x, z), z);
  b.push(f);
  b.kind = K_SCAFFOLD;
  b.mat = M_OAK;
  b.tFixed = on;
  b.tEnd = off;
  int n = (int)(w / 2.4f);
  for (int i = 0; i <= n; i++) {
    float u = mix(-w / 2, w / 2, i / (float)n);
    pole(b, v3(u, -.8f, 0), v3(u, 2.5f, 0), .09f);
    pole(b, v3(u, -.8f, -d), v3(u, 3.6f, -d), .09f);
    pole(b, v3(u, 2.45f, .4f), v3(u, 3.75f, -d - .3f), .07f);
  }
  pole(b, v3(-w / 2 - .3f, 2.5f, 0), v3(w / 2 + .3f, 2.5f, 0), .09f);
  pole(b, v3(-w / 2 - .3f, 3.6f, -d), v3(w / 2 + .3f, 3.6f, -d), .09f);
  b.mat = M_SCAFFOLD;
  int m = (int)(w / .30f);
  for (int i = 0; i < m; i++) {
    float u0 = -w / 2 - .3f + (w + .6f) * i / m, u1 = u0 + (w + .6f) / m - .015f;
    f3 q[8];
    for (int k = 0; k < 8; k++)
      q[k] = v3(k & 1 ? u1 : u0, (k & 4 ? 2.62f : 3.86f) + (k & 2 ? .04f : 0) + (i & 1 ? .025f : 0),
                k & 4 ? .75f : -d - .5f);
    b.hexa(q, 0);
  }
  for (int i = 0; i < n; i++) {
    float u = mix(-w / 2, w / 2, (i + .5f) / n);
    b.mat = M_SCAFFOLD;
    b.box(v3(u - .7f, .0f, -d * .55f), v3(u + .7f, .72f, -d * .55f + .7f), 0);
    b.mat = M_STONE;
    b.box(v3(u - .5f, .72f, -d * .55f + .08f), v3(u + .4f, 1.15f, -d * .55f + .6f), .02f);
  }
  b.tEnd = 9;
  b.tFixed = -1;
  b.pop();
}
static void stacks(Builder& b, float x, float z, float turn, float on, float a, float c) {
  // squared blocks that wait for their place; the heap shrinks as they are used
  Xf f = Xf::turn(turn);
  f.o = v3(x, groundAt(x, z), z);
  b.push(f);
  b.kind = K_SCAFFOLD;
  b.mat = M_STONE;
  int nx = 5 + (int)(b.rnd() * 5), ny = 2 + (int)(b.rnd() * 2), nz = 2;
  for (int j = 0; j < ny; j++)
    for (int i = 0; i < nx - j; i++)
      for (int k = 0; k < nz; k++) {
        float h = .42f, u = i * 1.12f + j * .5f, w = k * .78f;
        b.tFixed = on + .03f * b.rnd();
        b.tEnd = mix(a, c, clampf(1 - (j + b.rnd()) / ny, 0, 1));
        f3 e = v3(b.rnd(-.04f, .04f), 0, b.rnd(-.04f, .04f));
        b.box(v3(u, j * h, w) + e, v3(u + 1.02f, j * h + h - .01f, w + .70f) + e, .02f);
      }
  b.tEnd = 9;
  b.tFixed = -1;
  b.pop();
}

void yard(Jobs& J) {
  auto wall = [](float zone, float y) { return .012f + zone * .52f + .012f + .205f * y / 41; };
  for (int s = -1; s <= 1; s += 2) {
    J.add("yard", [=](Builder& b) {
      Xf side = frameAt(v3(0, 0, 0), v3(1, 0, 0), v3(0, 0, s));
      for (int i = 0; i < NAVE; i++) {
        float x0 = XN0 - (i + 1) * BL, zn = zoneOf(x0 + BL / 2);
        b.push(side);
        if (i)
          scaffold(
              b, x0, x0 + BL, 21.3f, -.1f, i % 2 ? 24.4f : 20.4f, [=](float y) { return wall(zn, y); },
              .012f + zn * .52f + .285f, i % 3 == 0);
        scaffold(
            b, x0 + 1.1f, x0 + BL - 1.1f, WO + 1.2f, 23.3f, 41.5f, [=](float y) { return wall(zn, y); },
            .012f + zn * .52f + .315f, false);
        b.pop();
      }
      for (int i = 0; i < CHOIR; i++) {
        float x0 = XC0 + i * BL, zn = zoneOf(x0 + BL / 2);
        b.push(side);
        if (i)
          scaffold(
              b, x0, x0 + BL, 21.3f, -.1f, 24.4f, [=](float y) { return wall(zn, y); }, .012f + zn * .52f + .285f,
              i == 1);
        scaffold(
            b, x0 + 1.1f, x0 + BL - 1.1f, WO + 1.2f, 23.3f, 41.5f, [=](float y) { return wall(zn, y); },
            .012f + zn * .52f + .315f, false);
        b.pop();
      }
      // transept front
      float zt = zoneOf(0);
      b.push(side);
      scaffold(
          b, -9.5f, 9.5f, 26.0f, -.1f, 52, [=](float y) { return .012f + zt * .52f + .02f + .215f * y / 41; },
          .012f + zt * .52f + .36f, true);
      b.pop();
    });
    J.add("yard", [=](Builder& b) {  // west front and its tower
      auto rise = [](float y) {
        static const f2 K[] = {{0, .555f},  {9, .590f},  {18, .632f}, {30, .690f},
                               {42, .765f}, {54, .795f}, {66, .862f}, {78, .915f}};
        for (int i = 0; i < 7; i++)
          if (y < K[i + 1].x) return mix(K[i].y, K[i + 1].y, std::max(0.f, (y - K[i].x) / (K[i + 1].x - K[i].x)));
        return .915f;
      };
      Xf w = frameAt(v3(0, 0, 0), v3(0, 0, s), v3(-1, 0, 0));
      b.push(w);
      scaffold(b, 8.4f, 19.5f, 75.0f, -.1f, 74, rise, .930f, true);
      b.pop();
      Xf o = frameAt(v3(0, 0, 0), v3(1, 0, 0), v3(0, 0, s));
      b.push(o);
      scaffold(b, -73.5f, -58.0f, 21.4f, -.1f, 74, rise, .925f, true);
      b.pop();
    });
  }
  J.add("yard", [=](Builder& b) {  // round the apse
    for (int k = 0; k < 9; k++) {
      float a = (k + .5f) * PI / 9 - PI / 2, r = 22.6f, hw = r * tanf(PI / 18) - .1f;
      f3 d = v3(cosf(a), 0, sinf(a));
      float zn = zoneOf(XC1 + d.x * r * .7f);
      b.push(frameAt(v3(XC1, 0, 0) + d * r, v3(-d.z, 0, d.x), d));
      scaffold(
          b, -hw, hw, 0, -.1f, k % 2 ? 26.5f : 22.4f, [=](float y) { return wall(zn, y); }, .012f + zn * .52f + .30f,
          k % 3 == 1);
      b.pop();
      b.push(frameAt(v3(XC1, 0, 0) + d * 9.6f, v3(-d.z, 0, d.x), d));
      scaffold(b, -1.1f, 1.1f, 0, 23.3f, 41.5f, [=](float y) { return wall(zn, y); }, .012f + zn * .52f + .325f, false);
      b.pop();
    }
  });
  J.add("yard", [=](Builder& b) {  // centring under every cross arch
    auto one = [&](float x, float hs, float y0, float rise) {
      float o = .012f + zoneOf(x) * .52f;
      b.push(frameAt(v3(x, 0, 0), v3(0, 0, 1), v3(1, 0, 0)));
      centring(b, hs, y0, rise, o + .236f, o + .322f);
      b.pop();
    };
    for (int i = 0; i <= NAVE; i++) one(XN0 - i * BL, WI - .35f, ySpr, yBoss - ySpr - .6f);
    for (int i = 0; i <= CHOIR; i++) one(XC0 + i * BL, WI - .35f, ySpr, yBoss - ySpr - .6f);
  });
  J.add("yard", [=](Builder& b) {
    auto deck = [&](f3 at, float turn, float span, float on, float off, float rope) {
      // long beams from wall head to wall head carry the crane
      b.kind = K_SCAFFOLD;
      b.mat = M_SCAFFOLD;
      b.tFixed = on - .004f;
      b.tEnd = off + .004f;
      for (int i = -3; i <= 3; i++) pole(b, at + v3(i * 1.15f, -.18f, -span), at + v3(i * 1.15f, -.18f, span), .15f);
      for (int i = 0; i < 9; i++)
        pole(b, at + v3(-3.9f, .02f, -2.0f + i * .5f), at + v3(3.9f, .02f, -2.0f + i * .5f), .05f);
      b.tEnd = 9;
      b.tFixed = -1;
      crane(b, at + v3(0, .08f, 0), turn, on, off, rope);
    };
    struct C {
      float x, turn, rope;
    };
    static const C K[] = {{24.5f, .5f, 17},   {11, 2.4f, 25},     {-1, 1.2f, 26},    {-13.5f, 3.5f, 28},
                          {-25.5f, 2.7f, 30}, {-37.0f, 3.4f, 27}, {-49.0f, 2.9f, 29}};
    for (const C& c : K) {
      float o = .012f + zoneOf(c.x) * .52f;
      deck(v3(c.x, 41.0f, 0), c.turn, 8.3f, o + .216f, o + .272f, c.rope);
    }
    for (int e = -1; e <= 1; e += 2) {
      deck(v3(-65.0f, 54.5f, e * 12.6f), 3.1f + e * .5f, 5.6f, .800f, .868f, 34);
      deck(v3(-65.0f, 73.6f, e * 12.6f), 3.14f + e * .7f, 5.6f, .925f, .957f, 46);
    }
    crane(b, v3(33, -.1f, 28.5f), 2.3f, .012f, .27f, 6);
    crane(b, v3(12, -.1f, -29.0f), -1.2f, .03f, .30f, 5);
    crane(b, v3(-40, -.1f, 29.5f), 1.9f, .24f, .56f, 6);
    crane(b, v3(-88, groundAt(-88, -8), -8), .3f, .40f, .80f, 5);
  });
  J.add("yard", [=](Builder& b) {
    shed(b, -92, -20, 0.2f, 15, 5, .004f, .880f);
    shed(b, -90, 24, 2.9f, 12, 4.5f, .010f, .872f);
    shed(b, 5, 38, 3.1f, 14, 4.6f, .003f, .50f);
    shed(b, -34, -37, .1f, 12, 4.6f, .10f, .70f);
    shed(b, 44, -33, -.6f, 11, 4.4f, .002f, .33f);
    for (int i = 0; i < 46; i++) {
      float x = b.rnd(-104, -80), z = b.rnd(-30, 30);
      if (fabsf(z) < 4 || (x < -84 && fabsf(z + 20) < 6) || (x < -83 && fabsf(z - 24) < 6)) continue;
      stacks(b, x, z, b.rnd(-.4f, .4f) + (b.rnd() < .5f ? 0 : 1.57f), .01f + .25f * b.rnd(), .45f, .86f);
    }
    for (int i = 0; i < 30; i++) {
      float x = b.rnd(-58, 40), s = b.rnd() < .5f ? -1 : 1;
      if (fabsf(x) < 12) continue;
      stacks(b, x, s * b.rnd(25, 30), b.rnd(-.3f, .3f), .005f + .2f * b.rnd(), .10f + zoneOf(x) * .5f,
             .30f + zoneOf(x) * .55f);
    }
    b.kind = K_SCAFFOLD;
    b.mat = M_SCAFFOLD;
    for (int i = 0; i < 9; i++) {
      float x = b.rnd(-104, -82), z = b.rnd(-28, 28), g = groundAt(x, z);
      b.tFixed = .01f + .2f * b.rnd();
      b.tEnd = .5f + .35f * b.rnd();
      for (int k = 0; k < 14; k++)
        pole(b, v3(x + b.rnd(-.2f, .2f), g + .1f + (k / 5) * .19f, z + (k % 5) * .22f),
             v3(x + 5.5f + b.rnd(-.4f, .4f), g + .1f + (k / 5) * .19f, z + (k % 5) * .22f + b.rnd(-.1f, .1f)), .09f);
    }
    b.tEnd = 9;
    b.tFixed = -1;
  });
}
