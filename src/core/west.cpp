// West front: three portals, open gallery, great rose, gallery of kings, two bell towers.
#include "plan.h"
#include "rose.h"
using namespace plan;

static const float XW = -70.0f;                                   // outer plane of the front
static const float UB[2] = {6.2f, 7.9f}, UC[2] = {15.3f, 17.0f};  // buttresses
static const float UT = 11.6f;                                    // tower axis

static void coursedBlock(Builder& b, float u0, float u1, float w0, float w1, float y0, float y1) {
  int layers = std::max(1, (int)lroundf((w1 - w0) / .95f));
  b.ashlar(
      y0, y1, w0, w1, [&](float, Builder::Spans& s) { s.push_back(v2(u0, u1)); }, .47f, .92f, layers, M_STONE_OUT,
      M_STONE_OUT);
}
static void bandAround(Builder& b, const Profile& P, float u0, float u1, float w0, float w1, float y) {
  b.lineRun(P, v3(u0 - .02f, y, w1), v3(u1 + .02f, y, w1), v3(0, 0, 1), v3(0, 1, 0), 1.1f);
  for (int e = 0; e < 2; e++)
    b.lineRun(P, v3(e ? u1 : u0, y, w0), v3(e ? u1 : u0, y, w1 + .15f), v3(e ? 1.f : -1.f, 0, 0), v3(0, 1, 0), 1.1f);
}
// A stepped buttress with canopied saints on its face
static void frontButtress(Builder& b, float u0, float u1, int seed) {
  const Profiles& P = prof();
  float m = (u0 + u1) / 2, hw = (u1 - u0) / 2;
  struct S {
    float y0, y1, w;
  } st[] = {{0, 1.7f, 3.75f},     {1.7f, 17.4f, 3.4f}, {17.4f, 35.4f, 2.7f},
            {35.4f, 41.4f, 2.3f}, {41.4f, 55, 1.7f},   {55, 67, 1.15f}};
  b.kind = K_BUTTRESS;
  b.mat = M_STONE_OUT;
  for (S& s : st) {
    b.sched(.62f + s.y0 * .0036f, .62f + s.y1 * .0036f, s.y0, s.y1);
    coursedBlock(b, u0, u1, -.05f, s.w, s.y0, s.y1);
    if (s.y0 > 1) bandAround(b, P.cornice, u0, u1, 0, s.w, s.y1 - .45f);
  }
  b.kind = K_ORNAMENT;
  auto niche = [&](float y, float w, float h, int k) {
    b.sched(.62f + y * .0036f, .64f + (y + 7) * .0036f, y, y + 6);
    b.box(v3(m - hw * .92f, y - .35f, w - .05f), v3(m + hw * .92f, y, w + .85f), .05f);
    for (int e = -1; e <= 1; e += 2) smallColumn(b, v3(m + e * hw * .78f, y, w + .66f), .085f, y + h + .55f);
    placeStatue(b, v3(m, y + .02f, w + .42f), v3(0, 0, 1), h, k, true);
    gable(b, v3(m - hw * .98f, y + h + .55f, 0), v3(m + hw * .98f, y + h + .55f, 0), hw * 3.3f, w - .02f, w + .82f,
          .24f);
  };
  niche(18.2f, 2.7f, 2.9f, seed);
  niche(27.0f, 2.7f, 2.9f, seed + 3);
  niche(42.0f, 1.7f, 2.9f, seed + 5);
  // Blind panels on the lower stage
  for (int e = -1; e <= 1; e += 2) smallColumn(b, v3(m + e * hw * .70f, 1.8f, 3.45f), .09f, 11.5f);
  gable(b, v3(m - hw * .9f, 11.5f, 0), v3(m + hw * .9f, 11.5f, 0), hw * 3.6f, 3.36f, 3.66f, .24f);
}
static void openGallery(Builder& b, float u0, float u1, float y, float h, float w, float pitch) {
  int n = std::max(1, (int)lroundf((u1 - u0) / pitch));
  float p = (u1 - u0) / n;
  Arc2 A(p / 2 - .10f, y + h * .62f, (p / 2 - .10f) * 1.45f);
  static const Profile ring = mirrored([] {
    std::vector<f2> v = {v2(0, 0), v2(.09f, 0), v2(.12f, .05f), v2(.17f, .09f), v2(.17f, .20f), v2(0, .20f)};
    return v;
  }());
  for (int i = 0; i <= n; i++) smallColumn(b, v3(u0 + p * i, y, w), .10f, y + h * .62f);
  std::vector<Opening> op;
  for (int i = 0; i < n; i++) {
    float c = u0 + p * (i + .5f);
    op.push_back({c, A, -99, .18f});
    b.archRing(ring, A, v3(c, 0, w), v3(1, 0, 0), v3(0, 1, 0), .5f);
    cuspedHead(b, prof().bar2, c, A, w);
  }
  b.ashlar(
      y + h * .62f, y + h, w - .17f, w + .17f, [&](float v, Builder::Spans& s) { cutSpans(u0, u1, op, v, s); }, .40f,
      .7f, 1, M_STONE_OUT, M_STONE_OUT);
}
static void kings(Builder& b, float u0, float u1, float w, int n, int seed) {
  const float y = 36.0f;
  float p = (u1 - u0) / n;
  Arc2 A(p / 2 - .09f, y + 3.15f, (p / 2 - .09f) * 1.3f);
  std::vector<Opening> op;
  for (int i = 0; i <= n; i++) smallColumn(b, v3(u0 + p * i, y, w + .62f), .085f, y + 3.15f);
  static const Profile ring =
      mirrored({v2(0, 0), v2(.10f, 0), v2(.14f, .05f), v2(.22f, .09f), v2(.22f, .18f), v2(0, .18f)});
  for (int i = 0; i < n; i++) {
    float c = u0 + p * (i + .5f);
    op.push_back({c, A, -99, .16f});
    b.archRing(ring, A, v3(c, 0, w + .60f), v3(1, 0, 0), v3(0, 1, 0), .5f);
    placeStatue(b, v3(c, y + .06f, w + .40f), v3(0, 0, 1), 3.05f,
                (seed + i) % 3 == 0   ? 0
                : (seed + i) % 3 == 1 ? 3
                                      : 6,
                true);
  }
  b.ashlar(
      y + 3.15f, y + 4.9f, w - .02f, w + .80f, [&](float v, Builder::Spans& s) { cutSpans(u0, u1, op, v, s); }, .42f,
      .8f, 1, M_STONE_OUT, M_STONE_OUT);
  b.box(v3(u0, y - .35f, w - .02f), v3(u1, y, w + .95f), .03f);
}

static void westWall(Builder& b) {
  const Profiles& P = prof();
  b.push(frameAt(v3(XW, 0, 0), v3(0, 0, 1), v3(-1, 0, 0)));
  const float yc = 28.4f, R = 5.25f;
  Arc2 none(.1f, -9, .1f), C(2.5f, 6.0f, 2.5f * 1.42f), S(1.55f, 5.0f, 1.55f * 1.42f), T(1.35f, 31.2f, 2.6f);
  std::vector<Opening> op = {{0, C, -1, .02f}};
  Opening r{0, none, 0, 0};
  r.round = true;
  r.vc = yc;
  r.r = R + .20f;
  op.push_back(r);
  for (int e = -1; e <= 1; e += 2) {
    op.push_back({e * UT, S, -1, .02f});
    for (int g = -1; g <= 1; g += 2) op.push_back({e * UT + g * 1.85f, T, 22.6f, .30f});
  }
  b.kind = K_WALL;
  auto solid = [&](float v, Builder::Spans& s) { cutSpans(-17, 17, op, v, s); };
  b.sched(.60f, .75f, 0, 41.4f);
  b.ashlar(0, 41.4f, -2.0f, 0, solid, .46f, .95f, 3, M_STONE, M_STONE_OUT);
  // Portals
  b.sched(.60f, .66f, 0, 16);
  b.mat = M_STONE_OUT;
  portal(b, 0, 2.5f, 7, 6.0f, 3.5f, true, 0);
  b.sched(.60f, .66f, 0, 16);
  b.mat = M_STONE_OUT;
  b.kind = K_WALL;
  {
    Arc2 E(2.5f + 7 * .44f, 6.0f, (2.5f + 7 * .44f) * 1.42f);
    std::vector<Opening> q = {{0, E, -1, .02f}};
    b.ashlar(
        0, 15.0f, 2.3f, 3.45f, [&](float v, Builder::Spans& s) { cutSpans(-6.2f, 6.2f, q, v, s); }, .46f, .85f, 1,
        M_STONE_OUT, M_STONE_OUT);
  }
  b.box(v3(-6.2f, 15.0f, 0), v3(0, 15.35f, 3.45f), .02f);
  b.box(v3(0, 15.0f, 0), v3(6.2f, 15.35f, 3.45f), .02f);
  b.kind = K_ORNAMENT;
  b.sched(.655f, .69f, 9, 22);
  {
    Arc2 E(2.5f + 7 * .44f, 6.0f, (2.5f + 7 * .44f) * 1.42f);
    gable(b, v3(-5.95f, 8.2f, 0), v3(5.95f, 8.2f, 0), 14.2f, 3.44f, 3.92f, .62f, &E, .04f, 0);
  }
  circleBar(b, P.bar0, v2(0, 16.6f), 1.05f, 3.98f, .6f);
  foils(b, P.bar1, v2(0, 16.6f), .90f, 6, PI / 2, 3.98f);
  placeStatue(b, v3(0, 15.75f, 4.0f), v3(0, 0, 1), 1.6f, 2, true);
  for (int e = -1; e <= 1; e += 2) {
    b.sched(.60f, .66f, 0, 16);
    b.mat = M_STONE_OUT;
    portal(b, e * UT, 1.55f, 4, 5.0f, 3.0f, true, e > 0 ? 3 : 6);
    b.sched(.60f, .66f, 0, 16);
    b.mat = M_STONE_OUT;
    b.kind = K_WALL;
    float s0 = 1.55f + 4 * .44f;
    Arc2 E(s0, 5.0f, s0 * 1.42f);
    std::vector<Opening> q = {{e * UT, E, -1, .02f}};
    float a = e > 0 ? UB[1] : -UC[0], c = e > 0 ? UC[0] : -UB[1];
    b.ashlar(
        0, 12.4f, 1.0f, 2.95f, [&](float v, Builder::Spans& s) { cutSpans(a, c, q, v, s); }, .46f, .85f, 2, M_STONE_OUT,
        M_STONE_OUT);
    b.box(v3(a, 12.4f, 0), v3(c, 12.7f, 2.95f), .02f);
    b.kind = K_ORNAMENT;
    b.sched(.655f, .69f, 7, 18);
    gable(b, v3(e * UT - 3.65f, 6.9f, 0), v3(e * UT + 3.65f, 6.9f, 0), 10.0f, 2.94f, 3.36f, .50f, &E, .04f, e * UT);
    circleBar(b, P.bar1, v2(e * UT, 12.9f), .70f, 3.42f, .5f);
    foils(b, P.bar2, v2(e * UT, 12.9f), .60f, 5, PI / 2, 3.42f);
  }
  // Open gallery above the portals
  b.sched(.68f, .71f, 17, 22);
  auto across = [&](const std::function<void(float, float, int)>& f) {
    f(-UC[0], -UB[1], 0);
    f(-UB[0], UB[0], 1);
    f(UB[1], UC[0], 2);
  };
  across([&](float a, float c, int) {
    openGallery(b, a, c, 17.2f, 3.9f, .85f, 1.24f);
    b.box(v3(a, 16.8f, 0), v3((a + c) / 2, 17.2f, 1.15f), .02f);
    b.box(v3((a + c) / 2, 16.8f, 0), v3(c, 17.2f, 1.15f), .02f);
    b.box(v3(a, 21.1f, 0), v3((a + c) / 2, 21.4f, 1.1f), .02f);
    b.box(v3((a + c) / 2, 21.1f, 0), v3(c, 21.4f, 1.1f), .02f);
  });
  // Tower windows
  b.sched(.69f, .74f, 21, 36);
  for (int e = -1; e <= 1; e += 2)
    for (int g = -1; g <= 1; g += 2) {
      float u = e * UT + g * 1.85f;
      b.mat = M_STONE_OUT;
      b.kind = K_TRACERY;
      Profile J = P.jamb;
      for (f2& q : J.p) q.x *= 1.2f;
      openingFrame(b, J, u, T, 22.6f, -.85f, .6f);
      tracery(b, u, T, 22.6f, -.85f, 1, 1);
      b.tFixed = .80f;
      pane(b, u, T, 22.6f, -.88f, G_TOWER + (g > 0), .8f);
      b.tFixed = -1;
      for (int q = -1; q <= 1; q += 2) smallColumn(b, v3(u + q * 1.50f, 22.4f, -.12f), .11f, 31.2f);
      gable(b, v3(u - 1.78f, 31.3f, 0), v3(u + 1.78f, 31.3f, 0), 4.2f, -.02f, .30f, .32f, &T, .33f, u);
    }
  // The great rose
  b.sched(.69f, .75f, 21, 36);
  b.mat = M_STONE;
  b.kind = K_TRACERY;
  Profile J = P.jamb;
  for (f2& q : J.p) q = v2(q.x * 1.55f, q.y * .8f - .06f);
  b.ribArc(
      J,
      [&](float t) {
        float a = t * 2 * PI;
        Frame f;
        f.o = v3(cosf(a) * R, yc + sinf(a) * R, -.95f);
        f.t = v3(-sinf(a), cosf(a), 0);
        f.a = v3(0, 0, 1);
        f.b = v3(cosf(a), sinf(a), 0);
        return f;
      },
      2 * PI * R, .62f, 3);
  roseWindow(b, v2(0, yc), R, -.95f, ROSE_W, G_ROSE_W, .97f);
  b.stones.back().t = .97f;
  b.windows.back().t = .97f;
  // hood over the rose
  b.mat = M_STONE_OUT;
  b.kind = K_ORNAMENT;
  {
    Arc2 H(5.95f, yc + .6f, 6.4f);
    static const Profile hood = mirrored({v2(0, 0), v2(.18f, 0), v2(.24f, .08f), v2(.24f, .30f), v2(0, .34f)});
    b.archRing(hood, H, v3(0, 0, .22f), v3(1, 0, 0), v3(0, 1, 0), .6f);
  }
  // Kings
  b.sched(.75f, .785f, 35, 42);
  across([&](float a, float c, int k) { kings(b, a, c, 0, k == 1 ? 9 : 5, k * 3); });
  for (int e = -1; e <= 1; e += 2) {
    kings(b, e > 0 ? UB[0] : -UB[1], e > 0 ? UB[1] : -UB[0], 2.3f, 1, e + 4);
    kings(b, e > 0 ? UC[0] : -UC[1], e > 0 ? UC[1] : -UC[0], 2.3f, 1, e + 7);
  }
  bandAround(b, P.cornice, -17, 17, -1, .85f, 41.0f);
  // Gallery between the towers, with a gable behind it
  b.sched(.80f, .84f, 41, 56);
  openGallery(b, -UB[0], UB[0], 42.0f, 5.4f, .45f, 1.55f);
  balustrade(b, v3(-UB[0], 47.5f, .45f), v3(UB[0], 47.5f, .45f), v3(0, 0, 1), 1.1f);
  b.box(v3(-UB[0], 41.4f, -2.0f), v3(0, 42.0f, .85f), .02f);
  b.box(v3(0, 41.4f, -2.0f), v3(UB[0], 42.0f, .85f), .02f);
  b.box(v3(-UB[0], 47.2f, .0f), v3(0, 47.5f, .8f), .02f);
  b.box(v3(0, 47.2f, .0f), v3(UB[0], 47.5f, .8f), .02f);
  placeStatue(b, v3(0, 48.0f, .1f), v3(0, 0, 1), 3.2f, 4, true);
  gable(b, v3(-7.6f, 41.4f, 0), v3(7.6f, 41.4f, 0), 13.6f, -4.6f, -4.0f, .7f);
  // Inside of the front: string courses and a blind arcade
  b.mat = M_STONE;
  b.kind = K_ORNAMENT;
  b.sched(.63f, .72f, 0, 22);
  stringCourse(b, P.string, -6.4f, 6.4f, 21.9f, -2.0f, -1);
  b.pop();
  b.push(frameAt(v3(XW, 0, 0), v3(0, 0, 1), v3(-1, 0, 0)));
  frontButtress(b, UB[0], UB[1], 1);
  frontButtress(b, -UB[1], -UB[0], 5);
  frontButtress(b, UC[0], UC[1], 2);
  frontButtress(b, -UC[1], -UC[0], 7);
  b.pop();
  b.mat = M_STONE;
}

static void tower(Builder& b, int e) {
  const Profiles& P = prof();
  const float hx = 5.8f, hz = 5.4f, wt = 1.85f, cx = XW - 0 + hx, cz = e * UT;
  float dt = e < 0 ? .02f : 0;
  struct Face {
    f3 d;
    float dist, half;
    int k;
  } F[4] = {{v3(-1, 0, 0), hx, hz, 0},
            {v3(0, 0, (float)e), hz, hx, 1},
            {v3(1, 0, 0), hx, hz, 2},
            {v3(0, 0, (float)-e), hz, hx, 3}};
  for (Face& f : F) {
    f3 t = simd_cross(v3(0, 1, 0), f.d);
    b.push(frameAt(v3(cx, 0, cz) + f.d * f.dist, t, f.d));
    float H = f.half - .0f;
    b.mat = M_STONE_OUT;
    // Lower stages; the west side belongs to the front, the inner side to the nave
    if (f.k == 1 || f.k == 2) {
      Arc2 W(1.95f, 10.0f, 3.4f), G(2.6f, yCap, 4.6f), T(1.35f, 31.2f, 2.6f);
      std::vector<Opening> op;
      if (f.k == 1) {
        op.push_back({0, W, 4.6f, .40f});
        for (int g = -1; g <= 1; g += 2) op.push_back({g * 1.85f, T, 22.6f, .30f});
      } else op.push_back({(float)(e > 0 ? 1 : -1) * 0.0f, G, -1, .88f});
      float a = -H, c = H;
      if (f.k == 1) {
        a = t.x > 0 ? -H + 2.0f : -H;
        c = t.x > 0 ? H : H - 2.0f;
      }
      b.kind = K_WALL;
      b.sched(.56f, .74f, 0, 41.4f);
      b.ashlar(
          0, 41.4f, -wt, 0, [&](float v, Builder::Spans& s) { cutSpans(a, c, op, v, s); }, .46f, .95f, 2, M_STONE,
          M_STONE_OUT);
      if (f.k == 2) {
        b.kind = K_ARCH;
        b.mat = M_STONE;
        b.archRing(P.arcIn, G, v3(0, 0, -wt / 2), v3(1, 0, 0), v3(0, 1, 0), .46f);
        b.archRing(P.arcOut, G, v3(0, 0, -wt / 2), v3(1, 0, 0), v3(0, 1, 0), .46f, .42f);
        for (int g = -1; g <= 1; g += 2)
          for (int q = 0; q < 2; q++) smallColumn(b, v3(g * 2.62f, 0, -wt * (q ? .25f : .75f)), .20f, yCap);
      } else {
        b.kind = K_TRACERY;
        b.sched(.58f, .74f, 0, 41);
        openingFrame(b, P.jamb, 0, W, 4.6f, -wt / 2, .62f);
        tracery(b, 0, W, 4.6f, -wt / 2, 1);
        b.tFixed = .80f;
        pane(b, 0, W, 4.6f, -wt / 2, G_AISLE + 5, .8f);
        b.tFixed = -1;
        for (int g = -1; g <= 1; g += 2) {
          Profile J = P.jamb;
          for (f2& q : J.p) q.x *= 1.15f;
          openingFrame(b, J, g * 1.85f, T, 22.6f, -.85f, .6f);
          tracery(b, g * 1.85f, T, 22.6f, -.85f, 1, 1);
          b.tFixed = .80f;
          pane(b, g * 1.85f, T, 22.6f, -.88f, G_TOWER + (g > 0), .8f);
          b.tFixed = -1;
          gable(b, v3(g * 1.85f - 1.78f, 31.3f, 0), v3(g * 1.85f + 1.78f, 31.3f, 0), 4.2f, -.02f, .30f, .32f, &T, .33f,
                g * 1.85f);
        }
        for (int g = -1; g <= 1; g += 2) {
          // side buttresses
          float u0 = g > 0 ? H - 1.7f : -H, u1 = u0 + 1.7f;
          b.kind = K_BUTTRESS;
          struct S {
            float y0, y1, w;
          } st[] = {{0, 17.4f, 3.2f}, {17.4f, 35.4f, 2.4f}, {35.4f, 41.4f, 1.9f}};
          for (S& q : st) {
            b.sched(.58f + q.y0 * .0040f, .58f + q.y1 * .0040f, q.y0, q.y1);
            coursedBlock(b, u0, u1, -.05f, q.w, q.y0, q.y1);
            bandAround(b, P.cornice, u0, u1, 0, q.w, q.y1 - .45f);
          }
          b.kind = K_ORNAMENT;
          float m = (u0 + u1) / 2;
          b.sched(.66f, .70f, 17, 25);
          placeStatue(b, v3(m, 18.2f, 2.85f), v3(0, 0, 1), 2.8f, g + 4, true);
          gable(b, v3(m - .8f, 21.7f, 0), v3(m + .8f, 21.7f, 0), 2.7f, 2.38f, 3.2f, .24f);
          for (int q = -1; q <= 1; q += 2) smallColumn(b, v3(m + q * .66f, 18.0f, 3.05f), .085f, 21.7f);
          b.box(v3(m - .82f, 17.7f, 2.3f), v3(m + .82f, 18.15f, 3.3f), .04f);
        }
      }
      b.kind = K_ORNAMENT;
      b.mat = M_STONE_OUT;
      b.sched(.74f, .77f, 35, 42);
      if (f.k == 1) { kings(b, -H + 1.7f, H - 1.7f, 0, 6, 2); }
      stringCourse(b, P.cornice, -H, H, 41.0f, 0, 1);
    }
    // Bell storey: open lancets with louvres on every side
    float base = .80f + dt, k = .0034f;
    b.kind = K_WALL;
    b.mat = M_STONE_OUT;
    b.sched(base, base + 26 * k, 41.4f, 67);
    Arc2 B(1.28f, 60.2f, 3.1f);
    std::vector<Opening> bo;
    for (int g = -1; g <= 1; g += 2) bo.push_back({g * 1.85f, B, 45.6f, .30f});
    bool ns = f.k & 1;
    float w0 = ns ? H - wt : H;
    b.ashlar(
        41.4f, 67, -wt, 0, [&](float v, Builder::Spans& s) { cutSpans(-w0, w0, bo, v, s); }, .47f, .95f, 2, M_STONE_OUT,
        M_STONE_OUT);
    for (int g = -1; g <= 1; g += 2) {
      b.kind = K_TRACERY;
      Profile J = P.jamb;
      for (f2& q : J.p) q.x *= 1.2f;
      openingFrame(b, J, g * 1.85f, B, 45.6f, -.9f, .62f);
      lineBar(b, P.bar0, v2(g * 1.85f, 45.6f), v2(g * 1.85f, 60.0f), -.9f, 1.4f);
      for (int q = -1; q <= 1; q += 2) {
        Arc2 L((1.28f - .11f) / 2, 59.6f, 1.5f);
        b.archRing(P.bar1, L, v3(g * 1.85f + q * .695f, 0, -.9f), v3(1, 0, 0), v3(0, 1, 0), .6f);
      }
      circleBar(b, P.bar1, v2(g * 1.85f, 61.75f), .52f, -.9f, .4f);
      foils(b, P.bar2, v2(g * 1.85f, 61.75f), .46f, 4, 0, -.9f);
      b.kind = K_TIMBER;
      b.mat = M_OAK;
      for (int i = 0; i < 15; i++) {
        float y = 45.9f + i * .95f;
        f3 h[8];
        for (int q = 0; q < 8; q++)
          h[q] = v3(g * 1.85f + (q & 1 ? 1.2f : -1.2f), y + (q & 4 ? 0 : .75f) + (q & 2 ? .05f : 0),
                    q & 4 ? -.95f : -1.75f);
        b.hexa(h, .008f);
      }
      b.mat = M_STONE_OUT;
      b.kind = K_ORNAMENT;
      for (int q = -1; q <= 1; q += 2)
        for (int r = 0; r < 2; r++) {
          smallColumn(b, v3(g * 1.85f + q * (1.42f + r * .20f), 45.4f, -.15f - .3f * (1 - r)), .10f, 60.2f);
        }
      gable(b, v3(g * 1.85f - 1.80f, 60.3f, 0), v3(g * 1.85f + 1.80f, 60.3f, 0), 5.9f, -.02f, .34f, .40f, &B, .34f,
            g * 1.85f);
    }
    if (f.k != 0)
      for (int g = -1; g <= 1; g += 2) {
        // slim buttresses at the corners of the open storey
        float u0 = g > 0 ? H - 1.6f : -H, u1 = u0 + 1.6f;
        b.kind = K_BUTTRESS;
        b.sched(base, base + 26 * k, 41.4f, 67);
        coursedBlock(b, u0, u1, -.05f, 1.5f, 41.4f, 55);
        bandAround(b, P.cornice, u0, u1, 0, 1.5f, 54.6f);
        coursedBlock(b, u0, u1, -.05f, 1.0f, 55, 67);
        b.kind = K_ORNAMENT;
        pinnacle(b, v3((u0 + u1) / 2, 55.0f, 1.32f), .55f, 1.8f, 3.4f);
      }
    b.kind = K_ORNAMENT;
    b.sched(base + .09f, base + .11f, 66, 70);
    {
      int nl = (int)(2 * H / .55f);
      b.begin();
      for (int i = 0; i < nl; i++)
        crocket(b, v3(-H + (i + .5f) * 2 * H / nl, 66.4f, .05f), v3(0, 0, 1), v3(0, 1, 0), .52f);
      b.end();
    }
    b.lineRun(P.cornice, v3(-H - 1.2f, 66.8f, 1.0f), v3(H + 1.2f, 66.8f, 1.0f), v3(0, 0, 1), v3(0, 1, 0), 1.2f);
    balustrade(b, v3(-H - .8f, 67.5f, 1.15f), v3(H + .8f, 67.5f, 1.15f), v3(0, 0, 1), 1.5f);
    for (int g = -1; g <= 1; g++) gargoyle(b, v3(g * (H - .3f), 66.6f, 1.3f), v3(0, 0, 1));
    b.pop();
  }
  // Platform and corner turrets
  b.push(Xf::move(cx, 0, cz));
  b.mat = M_STONE_OUT;
  b.kind = K_WALL;
  float base = .885f + dt;
  b.sched(base, base + .01f, 66, 68);
  for (int i = 0; i < 12; i++)
    for (int j = 0; j < 11; j++)
      b.box(v3(-hx - 1.1f + i * 1.15f, 67.0f, -hz - 1.1f + j * 1.182f),
            v3(-hx - 1.1f + (i + 1) * 1.15f, 67.45f, -hz - 1.1f + (j + 1) * 1.182f), .01f);
  b.kind = K_ORNAMENT;
  b.sched(base, base + .05f, 67, 84);
  for (int q = 0; q < 4; q++) {
    f3 c = v3(q & 1 ? hx : -hx, 67.4f, q & 2 ? hz : -hz);
    pinnacle(b, c, 1.9f, 4.2f, 9.6f);
    for (int r = 0; r < 4; r++) pinnacle(b, c + v3(r & 1 ? 1.0f : -1.0f, 0, r & 2 ? 1.0f : -1.0f), .52f, 2.6f, 3.6f);
  }
  for (int q = 0; q < 4; q++) {
    f3 c = q & 1 ? v3(0, 67.4f, q & 2 ? hz + .6f : -hz - .6f) : v3(q & 2 ? hx + .6f : -hx - .6f, 67.4f, 0);
    pinnacle(b, c, .8f, 2.4f, 4.2f);
  }
  b.pop();
  b.mat = M_STONE;
}

// The first bay of the nave, between the towers
static void towerBay(Builder& b) {
  const Profiles& P = prof();
  const float x0 = -68.0f, L = 9.0f;
  for (int e = -1; e <= 1; e += 2) {
    b.push(frameAt(v3(x0, 0, 0), v3(1, 0, 0), v3(0, 0, e)));
    Arc2 G(2.7f, yCap, 4.7f);
    std::vector<Opening> op = {{4.6f, G, -1, .88f}};
    b.kind = K_WALL;
    b.mat = M_STONE;
    b.sched(.56f, .74f, 0, 41);
    b.ashlar(
        0, 41.4f, WI, WI + 1.85f, [&](float v, Builder::Spans& s) { cutSpans(-2.0f, L + .7f, op, v, s); }, .46f, .95f,
        2, M_STONE, M_STONE);
    b.kind = K_ARCH;
    b.archRing(P.arcIn, G, v3(4.6f, 0, WI + .92f), v3(1, 0, 0), v3(0, 1, 0), .46f);
    b.archRing(P.arcOut, G, v3(4.6f, 0, WI + .92f), v3(1, 0, 0), v3(0, 1, 0), .46f, .42f);
    for (int g = -1; g <= 1; g += 2)
      for (int q = 0; q < 2; q++) smallColumn(b, v3(4.6f + g * 2.72f, 0, WI + (q ? .4f : 1.4f)), .20f, yCap);
    b.kind = K_ORNAMENT;
    stringCourse(b, P.string, 0, L, yTri - .05f, WI, -1);
    stringCourse(b, P.string, 0, L, yTri1 - .02f, WI, -1);
    Arc2 W(3.2f, 31.7f, 5.05f);
    b.kind = K_TRACERY;
    openingFrame(b, P.bar0, 4.5f, W, yClr + .4f, WI - .02f, .62f);
    tracery(b, 4.5f, W, yClr + .4f, WI - .02f, 2);
    // Piers at both ends of the bay
    b.kind = K_PIER;
    b.push(Xf::move(L, 0, 0));
    f3 at = v3(0, 0, NW);
    b.sched(.545f, .60f, 0, yCap);
    pierBase(b, at, P.crossPier, 0, 1.3f);
    drums(b, at, P.crossPier, 1.3f, yCap - 1.05f, .62f);
    capital(b, at, P.crossPier, yCap - 1.05f, 1.05f, .46f, 40);
    wallShafts(b, .99f, yCap, P.bundle);
    b.pop();
    b.push(Xf::move(.15f, 0, 0));
    b.sched(.56f, .66f, 0, ySpr);
    pierBase(b, v3(0, 0, WI), P.bundle, 0, 1.0f);
    drums(b, v3(0, 0, WI), P.bundle, 1.0f, ySpr - .95f, 1.4f);
    capital(b, v3(0, 0, WI), P.bundle, ySpr - .95f, .95f, .40f, 16);
    b.pop();
    b.pop();
  }
  b.push(Xf::move(x0, 0, 0));
  highRib(b, 1);
  highBay(b, L, 1);
  b.pop();
  b.push(Xf::move(-66.0f, 0, 0));
  roofBay(b, 7.0f, 1);
  b.pop();
  floorBay(b, x0, -59.0f, -WI, WI, 1, 1);
  for (int e = -1; e <= 1; e += 2) floorBay(b, -68.0f, -59.0f, e > 0 ? WI : -15.4f, e > 0 ? 15.4f : -WI, 1, 0);
  // Low vaults inside the towers
  for (int e = -1; e <= 1; e += 2) {
    VaultSpec v;
    v.c = {v3(-67.6f, 0, e * 8.6f), v3(-60.7f, 0, e * 8.6f), v3(-60.7f, 0, e * 14.7f), v3(-67.6f, 0, e * 14.7f)};
    v.y0 = yCap;
    v.boss = 15.2f;
    v.diag = &P.aisleDiag;
    v.diagDepth = .42f;
    v.thick = .2f;
    v.bossR = .3f;
    for (auto& q : v.e) q = {.3f, 14.6f, &P.wallRib, .36f};
    ribVault(b, v, 1, S_AVAULT, S_AVAULT);
    f3 mid = v3(-64.15f, 0, e * 11.65f);
    for (f3 c : v.c) {  // shafts carry the corners of the vault
      f3 in = norm(v3(mid.x > c.x ? 1 : -1, 0, mid.z > c.z ? 1 : -1));
      b.push(frameAt(c + in * .10f, simd_cross(v3(0, 1, 0), -in), -in));
      b.kind = K_PIER;
      b.mat = M_STONE;
      b.sched(.56f, .62f, 0, yCap);
      pierBase(b, v3(0, 0, 0), P.respond, 0, 1.0f);
      drums(b, v3(0, 0, 0), P.respond, 1.0f, yCap - .75f, 1.1f);
      capital(b, v3(0, 0, 0), P.respond, yCap - .75f, .75f, .34f, 12);
      b.pop();
    }
  }
}

void westFront(Jobs& J) {
  J.add("west", westWall);
  J.add("west", [](Builder& b) { tower(b, 1); });
  J.add("west", [](Builder& b) { tower(b, -1); });
  J.add("west", towerBay);
}
