// Crossing, transept, choir, apse with ambulatory and seven chapels.
#include "plan.h"
#include "rose.h"
using namespace plan;

static void lead(Builder& b, f3 a0, f3 a1, f3 c0, f3 c1, f3 n, int cols, int rows) {  // a: eaves, c: top
  uint8_t km = b.mat;
  b.mat = M_LEAD;
  for (int i = 0; i < cols; i++)
    for (int j = 0; j < rows; j++) {
      f3 q[8];
      for (int k = 0; k < 8; k++) {
        float u = (i + (k & 1)) / (float)cols, v = (j + ((k >> 1) & 1)) / (float)rows;
        q[k] = mix(mix(a0, a1, u), mix(c0, c1, u), v) +
               n * (k & 4 ? .05f + .008f * (rows - j) + (k & 2 ? 0 : .014f) : -.03f);
      }
      b.hexa(q, .004f);
    }
  b.begin();
  for (int i = 0; i <= cols; i++) {
    float u = i / (float)cols;
    b.tube({mix(a0, a1, u) + n * .09f, mix(c0, c1, u) + n * .06f}, {v2(.035, .035), v2(.03, .03)}, 6, norm(a1 - a0),
           false);
  }
  b.end();
  b.mat = km;
}
static Ring at3(f3 c, float y, float off, float s = 1) {
  return {{v3(c.x, y, c.z), v3(1, 0, 0), v3(0, 0, -1), v3(0, 1, 0)}, off, s};
}

// Rose window in the wall plane. The glass painter uses the same numbers.
void roseWindow(Builder& b, f2 c, float R, float z, const RoseSpec& S, int tex, float open) {
  const Profiles& P = prof();
  float bw = .11f;
  Profile rim = P.bar0;
  for (f2& q : rim.p) q *= v2(1.5f, 1.35f);
  circleBar(b, rim, c, R - .10f, z, .6f);
  circleBar(b, P.bar1, c, S.r0 * R, z, .5f);
  foils(b, P.bar2, c, S.r0 * R - .06f, 8, 0, z);
  float hs = tanf(PI / S.n) * S.r2 * R - bw * .6f;
  for (int i = 0; i < S.n; i++) {
    float a = (i + .5f) * 2 * PI / S.n, m = i * 2 * PI / S.n;
    f2 d = v2(cosf(a), sinf(a)), e = v2(cosf(m), sinf(m));
    lineBar(b, P.bar1, c + d * S.r0 * R, c + d * S.r2 * R, z, .9f);
    f2 k = c + d * (S.r1 * R);
    circleBar(b, P.bar2, k, .10f, z, .3f);
    Arc2 A(hs, 0, hs * 1.15f);
    b.archRing(P.bar1, A, v3(c.x + e.x * S.r2 * R, c.y + e.y * S.r2 * R, z), v3(-e.y, e.x, 0), v3(e.x, e.y, 0), .45f,
               .05f);
    std::vector<Disc> T = {
        {v2(-hs * .42f, -hs * .1f), hs * .56f}, {v2(hs * .42f, -hs * .1f), hs * .56f}, {v2(0, hs * .55f), hs * .48f}};
    Xf f;
    f.x = v3(-e.y, e.x, 0);
    f.y = v3(e.x, e.y, 0);
    f.o = v3(c.x + e.x * S.r2 * R, c.y + e.y * S.r2 * R, z);
    b.push(f);
    unionArcs(
        b, P.bar2, T,
        [&](f2 p) {
          return p.y > -hs * .2f && fabsf(p.x) < A.halfWidthAt(p.y) - .01f && (fabsf(p.x) > hs * .5f || p.y > hs * .2f);
        },
        0);
    b.pop();
    f2 o = c + d * S.r3 * R;
    float rr = S.r3 * R * sinf(PI / S.n) * S.fill;
    circleBar(b, P.bar1, o, rr, z, .5f);
    foils(b, P.bar2, o, rr - .06f, 4, a, z);
    f2 o2 = c + e * S.r4 * R;
    circleBar(b, P.bar2, o2, S.q * R, z, .4f);
  }
  roundPane(b, c, R - .06f, z, tex, open);
}

// Deep portal: stepped arches with small figures, saints on the jambs, a carved field over the doors
void portal(Builder& b, float u, float hw, int n, float ys, float w1, bool figures, int seedKind) {
  const Profiles& P = prof();
  const float dw = .50f, ds = .44f;
  uint8_t km = b.mat;
  static const Profile order = mirrored([] {
    std::vector<f2> h = {v2(0, 0), v2(.10f, 0), v2(.13f, .05f)};
    auto a = arcPts(v2(.185f, .06f), .062f, -130, 60, 6);
    h.insert(h.end(), a.begin(), a.end());
    h.insert(h.end(), {v2(.25f, .15f), v2(.255f, .46f), v2(0, .46f)});
    return h;
  }());
  float w0 = w1 - n * dw;
  for (int k = 0; k < n; k++) {
    float s = hw + k * ds, w = w0 + (k + .5f) * dw;
    Arc2 A(s, ys, s * 1.42f);
    b.kind = K_ARCH;
    b.archRing(order, A, v3(u, 0, w), v3(1, 0, 0), v3(0, 1, 0), .52f);
    if (figures && k > 0) {  // small seated figures follow the arch
      int m = (int)(A.len() / .82f);
      for (int e = -1; e <= 1; e += 2)
        for (int i = 0; i < m; i++) {
          float t = (i + .55f) / m;
          f2 p = A.at(t, -.02f), d = A.tan(t);
          f3 at = v3(u + e * p.x, p.y, w + .05f), up = norm(v3(e * d.x, d.y, 0));
          (void)up;
          b.begin();
          Xf x;
          x.o = at - v3(e * .08f, 0, 0) + v3(0, 0, .0f);
          x.y = up;
          x.z = norm(v3(-e * d.y * .55f, d.x * .55f, 1));
          x.z = norm(x.z - up * simd_dot(x.z, up));
          x.x = simd_cross(x.y, x.z);
          b.mesh(statue(seedKind + i + k * 3 + (e > 0), false), x.then(Xf::scale(.60f / 1.8f)));
          b.end();
        }
    }
    b.kind = K_PIER;
    for (int e = -1; e <= 1; e += 2) {
      float x0 = u + e * s, x1 = u + e * (s + ds);
      float a = std::min(x0, x1), c = std::max(x0, x1);
      int nb = (int)(ys / .5f);
      for (int i = 0; i < nb; i++) b.box(v3(a, ys * i / nb, w - dw / 2), v3(c, ys * (i + 1) / nb, w + dw / 2), .015f);
      f3 col = v3(x0 + e * .02f, 0, w + dw * .42f);
      smallColumn(b, v3(col.x, 0, col.z), .13f, 1.75f);
      if (figures && ys > 5) {
        placeStatue(b, v3(col.x - e * .05f, 1.86f, col.z + .06f), norm(v3((float)-e * .55f, 0, 1)), 2.25f,
                    seedKind + k * 2 + (e > 0), true);
        gable(b, v3(col.x - .24f, 4.30f, 0), v3(col.x + .24f, 4.30f, 0), .62f, col.z - .12f, col.z + .28f, .11f);
        smallColumn(b, v3(col.x, 4.35f, col.z - .06f), .10f, ys, true);
      } else smallColumn(b, v3(col.x, 1.75f, col.z), .11f, ys, true);
    }
  }
  // Solid masonry behind the steps; without it the arches push the thin jambs over
  b.kind = K_WALL;
  const float so = hw + n * ds;
  for (int k = 0; k < n; k++) {
    float r = hw + k * ds, w = w0 + (k + .5f) * dw;
    Arc2 A(r, ys, r * 1.42f);
    b.ashlar(
        0, ys + r * 1.0f, w - dw / 2, w + dw / 2,
        [&](float v, Builder::Spans& q) {
          float in = v < ys ? r + ds : A.halfWidthAt(v, .46f);
          if (in < so - .12f) {
            q.push_back(v2(u - so, u - in));
            q.push_back(v2(u + in, u + so));
          }
        },
        .50f, .9f, 1);
  }
  // Field over the doors
  Arc2 A(hw, ys, hw * 1.42f);
  b.kind = K_WALL;
  float lintel = ys - .55f;
  b.ashlar(
      lintel, ys + hw * 1.42f, w0 - .55f, w0 - .12f,
      [&](float v, Builder::Spans& s) {
        float k = A.halfWidthAt(v);
        if (k > .05f) s.push_back(v2(u - k, u + k));
      },
      .55f, 1.1f, 1);
  if (figures) {
    float y = ys + .05f, h = std::min(1.25f, hw * .44f);
    for (int row = 0; row < 3 && y < ys + hw * 1.25f; row++) {
      float k = A.halfWidthAt(y + h * .8f) - .14f;
      int m = std::max(1, (int)(2 * k / (h * .40f)));
      b.lineRun(P.string, v3(u - A.halfWidthAt(y), y - .10f, w0 - .14f), v3(u + A.halfWidthAt(y), y - .10f, w0 - .14f),
                v3(0, 0, 1), v3(0, 1, 0), 1.0f);
      if (row == 2) {
        placeStatue(b, v3(u, y + .22f, w0 + .02f), v3(0, 0, 1), h * 1.25f, 2, true);
        for (int e = -1; e <= 1; e += 2)
          placeStatue(b, v3(u + e * h * .55f, y + .2f, w0 - .02f), norm(v3(-e * .8f, 0, 1)), h * .80f, 4, true);
      } else
        for (int i = 0; i < m; i++)
          placeStatue(b, v3(u - k + 2 * k * (i + .5f) / m, y + .2f, w0 + .0f), norm(v3(b.rnd(-.4f, .4f), 0, 1)),
                      h * b.rnd(.88f, 1.0f), seedKind + i * 3 + row, true);
      y += h + .26f;
      h *= .92f;
    }
  }
  // Doors with iron scrolls and a central post
  when(b, S_FIT, .9f, 0, 6);
  b.kind = K_FURNITURE;
  float d0 = w0 - .32f;
  for (int e = -1; e <= 1; e += 2) {
    b.mat = M_WOOD;
    int m = std::max(3, (int)(hw / .32f));
    for (int i = 0; i < m; i++)
      b.box(v3(u + (e > 0 ? .16f : -hw) + (hw - .16f) * i / m, .05f, d0 - .09f),
            v3(u + (e > 0 ? .16f : -hw) + (hw - .16f) * (i + 1) / m, lintel, d0), .012f);
    b.mat = M_IRON;
    b.begin();
    for (int r = 0; r < 3; r++) {
      float y = mix(.7f, lintel - .7f, r / 2.0f), xh = u + e * hw * .985f;
      b.tube({v3(xh, y, d0 + .02f), v3(u + e * .28f, y, d0 + .02f)}, {v2(.028, .045), v2(.02, .03)}, 5, v3(0, 0, 1));
      for (int q = 0; q < 4; q++)
        for (int g = -1; g <= 1; g += 2) {
          float x = mix(xh, u + e * .3f, (q + .5f) / 4), rr = hw * .105f;
          std::vector<f3> p;
          std::vector<f2> rad;
          for (int k = 0; k <= 12; k++) {
            float a = k / 12.0f * 4.6f, l = rr * (1 - k / 18.0f);
            p.push_back(v3(x - e * l * sinf(a), y + g * (rr - l * cosf(a)), d0 + .02f));
            rad.push_back(v2(.012, .022));
          }
          b.tube(p, rad, 4, v3(0, 0, 1));
        }
    }
    b.end();
  }
  b.mat = km;
  if (hw > 1.5f) {
    smallColumn(b, v3(u, 0, d0 + .12f), .16f, 1.5f);
    placeStatue(b, v3(u, 1.6f, d0 + .16f), v3(0, 0, 1), 2.3f, 4, true);
    smallColumn(b, v3(u, 4.0f, d0 + .10f), .12f, lintel);
  }
}

static void crossing(Builder& b) {
  const Profiles& P = prof();
  float z = zoneOf(0);
  for (int i = 0; i < 4; i++) {
    f3 at = v3(i & 1 ? NW : -NW, 0, i & 2 ? NW : -NW);
    b.kind = K_PIER;
    b.mat = M_STONE;
    when(b, S_BASE, z, 0, 1);
    pierBase(b, at, P.crossPier, 0, 1.45f);
    when(b, S_LOW, z, 0, 12);
    drums(b, at, P.crossPier, 1.45f, 12, .62f);
    when(b, S_TRI, z, 12, ySpr);
    drums(b, at, P.crossPier, 12, ySpr - 1.3f, .66f);
    capital(b, at, P.crossPier, ySpr - 1.3f, 1.3f, .50f, 40);
    drums(b, at, P.crossPier, ySpr, ySpr + 3.4f, .7f);
  }
  Arc2 A(WI - .36f, ySpr, 37.9f - ySpr);
  b.kind = K_RIB;
  when(b, S_RIB, z, ySpr, 38.6f);
  for (int e = -1; e <= 1; e += 2) {
    b.archRing(P.great, A, v3(e * NW, 0, 0), v3(0, 0, 1), v3(0, 1, 0), .62f);
    b.archRing(P.great, A, v3(0, 0, e * NW), v3(1, 0, 0), v3(0, 1, 0), .62f);
  }
  VaultSpec v;
  float w = NW - .55f;
  v.c = {v3(-w, 0, -w), v3(w, 0, -w), v3(w, 0, w), v3(-w, 0, w)};
  v.y0 = ySpr;
  v.boss = 39.7f;
  v.diag = &P.diag;
  v.diagDepth = .52f;
  v.thick = .28f;
  v.bossR = .95f;
  v.course = .30f;
  v.block = .60f;
  for (auto& e : v.e) e = {0, 38.1f, nullptr, .80f};
  ribVault(b, v, z, S_RIB, S_WEB);
  for (int s = 0; s < 4; s++) {
    Xf f = frameAt(v3(0, 0, 0), s & 1 ? v3(0, 0, s & 2 ? 1 : -1) : v3(s & 2 ? 1 : -1, 0, 0),
                   s & 1 ? v3(1, 0, 0) : v3(0, 0, 1));
    b.push(f);
    roofBay(b, NW, z);
    b.pop();
  }
}

// Slender spire over the crossing: oak covered with lead
static void fleche(Builder& b) {
  b.sched(.62f, .74f, 48, 100);
  const Profile& O = prof().oct;
  b.kind = K_ROOF;
  b.mat = M_LEAD;
  f3 c = v3(0, 0, 0);
  auto seg = [&](float y0, float r0, float y1, float r1, int n) {
    for (int i = 0; i < n; i++)
      b.loftStone(O,
                  {at3(c, mix(y0, y1, i / (float)n), 0, mix(r0, r1, i / (float)n)),
                   at3(c, mix(y0, y1, (i + 1) / (float)n), 0, mix(r0, r1, (i + 1) / (float)n))},
                  .012f);
  };
  seg(47, 3.3f, 56.4f, 3.05f, 8);
  seg(56.4f, 3.35f, 57.0f, 3.25f, 1);
  for (int f = 0; f < 2; f++) {
    // two open lanterns
    float y0 = f ? 65.5f : 57.0f, r = f ? 1.95f : 2.75f, h = f ? 5.2f : 6.6f;
    for (int i = 0; i < 8; i++) {
      float a = PI / 8 + i * PI / 4;
      f3 d = v3(cosf(a), 0, sinf(a)), p = c + d * r;
      b.begin();
      b.tube({p + v3(0, y0, 0), p + v3(0, y0 + h, 0)}, {v2(.17, .17), v2(.15, .15)}, 8, v3(1, 0, 0));
      b.end();
      float m = a + PI / 8;
      f3 dm = v3(cosf(m), 0, sinf(m)), t = v3(-sinf(m), 0, cosf(m));
      float hw = r * sinf(PI / 8) - .06f;
      Xf x;
      x.x = t;
      x.z = dm;
      x.o = dm * (r * cosf(PI / 8));
      b.push(x);
      Arc2 A(hw, y0 + h * .52f, hw * 1.7f);
      b.archRing(prof().bar1, A, v3(0, 0, 0), v3(1, 0, 0), v3(0, 1, 0), .8f);
      cuspedHead(b, prof().bar2, 0, A, 0);
      gable(b, v3(-hw * 1.05f, y0 + h * .70f, 0), v3(hw * 1.05f, y0 + h * .70f, 0), hw * 3.0f, -.06f, .10f, .24f);
      balustrade(b, v3(-hw, y0 + .05f, .05f), v3(hw, y0 + .05f, .05f), v3(0, 0, 1), .95f);
      b.pop();
      pinnacle(b, p * 1.10f + v3(0, y0 + h * .78f, 0), .34f, .7f, 2.4f);
      if (!f) {
        placeStatue(b, d * 4.6f + v3(0, 51.4f - .3f * (i & 1), 0), d, 2.6f, i, true);
        b.lathe(d * 4.6f, {v2(.42f, 48.2f), v2(.42f, 51.2f), v2(.50f, 51.35f)}, 8, true);
      }
    }
    seg(y0 - .15f, r + .25f, y0 + .1f, r + .3f, 1);
    seg(y0 + h, r + .10f, y0 + h + .45f, r + .22f, 1);
    if (!f) seg(y0 + h + .45f, r + .1f, 65.5f, 2.1f, 2);
  }
  float y0 = 71.1f, y1 = 97;
  int n = 22;
  for (int i = 0; i < n; i++) {
    float a = i / (float)n, e = (i + 1) / (float)n, ra = mix(1.85f, .10f, powf(a, .92f)),
          rb = mix(1.85f, .10f, powf(e, .92f));
    b.begin();
    b.loft(O, {at3(c, mix(y0, y1, a), 0, ra), at3(c, mix(y0, y1, e), 0, rb)});
    for (int k = 0; k < 8; k++) {
      float g = PI / 8 + k * PI / 4;
      f3 d = v3(cosf(g), 0, sinf(g));
      crocket(b, d * ((ra + rb) / 2) + v3(0, mix(y0, y1, (a + e) / 2), 0), d, v3(0, 1, 0), mix(.52f, .22f, a));
    }
    b.end();
  }
  b.mat = M_GOLD;
  b.lathe(c, {v2(.05f, 97), v2(.30f, 97.25f), v2(.34f, 97.45f), v2(.30f, 97.65f), v2(.05f, 97.9f)}, 14);
  b.begin();
  b.tube({v3(0, 97.8f, 0), v3(0, 100.9f, 0)}, {v2(.07, .07), v2(.05, .05)}, 6, v3(1, 0, 0));
  b.tube({v3(0, 99.7f, -.95f), v3(0, 99.7f, .95f)}, {v2(.05, .05), v2(.05, .05)}, 6, v3(1, 0, 0));
  b.tube({v3(-.42f, 101.05f, 0), v3(-.12f, 101.0f, 0), v3(.15f, 101.08f, 0), v3(.30f, 101.30f, 0), v3(.40f, 101.48f, 0),
          v3(.52f, 101.45f, 0)},
         {v2(.03, .22), v2(.10, .15), v2(.11, .14), v2(.06, .08), v2(.05, .07), v2(.01, .01)}, 8, v3(0, 0, 1));
  b.end();
  b.mat = M_STONE;
}

static void transeptFront(Builder& b, float s) {
  const Profiles& P = prof();
  float z = zoneOf(0) + .04f;
  b.push(frameAt(v3(0, 0, s * ZT), v3(1, 0, 0), v3(0, 0, s)));
  // Openings: portal, two lancets, a glazed gallery, the rose
  std::vector<Opening> op;
  Arc2 D(1.9f, 4.7f, 1.9f * 1.42f), L(.92f, 9.0f, 1.9f), G(.86f, 17.3f, 1.55f), none(.1f, -9, .1f);
  op.push_back({0, D, -1, .02f});
  for (int e = -1; e <= 1; e += 2) op.push_back({e * 4.75f, L, 4.6f, .28f});
  for (int i = 0; i < 6; i++) op.push_back({(i - 2.5f) * 2.14f, G, 12.7f, .16f});
  const float yc = 28.7f, R = 5.85f;
  Opening r{0, none, 0, 0};
  r.round = true;
  r.vc = yc;
  r.r = R + .22f;
  op.push_back(r);
  b.kind = K_WALL;
  b.mat = M_STONE;
  when(b, S_LOW, z, 0, 20);
  auto solid = [&](float v, Builder::Spans& sp) { cutSpans(-7.4f, 7.4f, op, v, sp); };
  b.ashlar(0, 20, -.75f, .75f, solid, .45f, .85f, 2, M_STONE, M_STONE_OUT);
  when(b, S_CLR, z, 20, yTop);
  b.ashlar(20, yTop + .6f, -.75f, .75f, solid, .44f, .85f, 2, M_STONE, M_STONE_OUT);
  when(b, S_LOW, z, 0, 14);
  b.mat = M_STONE_OUT;
  portal(b, 0, 1.9f, 4, 4.7f, 2.5f, true, s > 0 ? 1 : 5);
  when(b, S_ARC, z, 5, 17);
  {
    Arc2 E(1.9f + 4 * .44f, 4.7f, (1.9f + 4 * .44f) * 1.42f);
    gable(b, v3(-4.05f, 6.6f, 0), v3(4.05f, 6.6f, 0), 9.4f, 2.0f, 2.45f, .48f, &E, .04f, 0);
  }
  when(b, S_LOW, z, 0, 14);
  for (int e = -1; e <= 1; e += 2)
    for (int i = 0; i < 9; i++)
      b.box(v3(e > 0 ? 3.66f : -4.4f, i * .95f, .7f), v3(e > 0 ? 4.4f : -3.66f, (i + 1) * .95f, 2.5f), .015f);
  b.mat = M_STONE;
  for (int e = -1; e <= 1; e += 2) {
    openingFrame(b, P.jamb, e * 4.75f, L, 4.6f, 0, .6f);
    b.kind = K_TRACERY;
    tracery(b, e * 4.75f, L, 4.6f, 0, 0);
    when(b, S_GLASS, z, 0, 20);
    pane(b, e * 4.75f, L, 4.6f, 0, G_LANCET + (e > 0) + (s > 0 ? 2 : 0), .8f);
    when(b, S_LOW, z, 0, 14);
  }
  when(b, S_TRI, z, 12, 20);
  for (int i = 0; i < 6; i++) {
    float u = (i - 2.5f) * 2.14f;
    openingFrame(b, P.bar1, u, G, 12.7f, 0, .6f);
    cuspedHead(b, P.bar2, u, G, 0);
    when(b, S_GLASS, z, 0, 20);
    pane(b, u, G, 12.7f, 0, G_LANCET + (i + (s > 0 ? 2 : 0)) % 4, .85f);
    when(b, S_TRI, z, 12, 20);
    for (int e = -1; e <= 1; e += 2)
      if (e > 0 || i == 0) smallColumn(b, v3(u + e * 1.07f, 12.7f, -.60f), .08f, 17.3f);
  }
  stringCourse(b, P.string, -6.4f, 6.4f, 11.9f, -.75f, -1);
  stringCourse(b, P.string, -6.4f, 6.4f, 19.9f, -.75f, -1);
  stringCourse(b, P.cornice, -7.4f, 7.4f, 19.6f, .75f, 1);
  b.mat = M_STONE_OUT;
  balustrade(b, v3(-7.2f, 20.3f, 1.05f), v3(7.2f, 20.3f, 1.05f), v3(0, 0, 1), 1.1f);
  b.mat = M_STONE;
  // Rose
  when(b, S_CLR, z, 20, 40);
  b.kind = K_TRACERY;
  Profile J = P.jamb;
  for (f2& q : J.p) q = v2(q.x * .95f, q.y * .8f - .06f);
  b.ribArc(
      J,
      [&](float t) {
        float a = t * 2 * PI;
        Frame f;
        f.o = v3(cosf(a) * (R - .02f), yc + sinf(a) * (R - .02f), 0);
        f.t = v3(-sinf(a), cosf(a), 0);
        f.a = v3(0, 0, 1);
        f.b = v3(cosf(a), sinf(a), 0);
        return f;
      },
      2 * PI * R, .62f, 3);
  roseWindow(b, v2(0, yc), R, 0, ROSE_T, G_ROSE_T + (s > 0), .95f);
  {
    Stone& g = b.stones.back();
    g.t = .012f + z * .52f + .335f;
    b.windows.back().t = g.t;
  }
  // Corner turrets, gable, crest
  b.mat = M_STONE_OUT;
  b.kind = K_BUTTRESS;
  for (int e = -1; e <= 1; e += 2) {
    when(b, S_BUT, z, 0, 44);
    float a = e > 0 ? 7.35f : -9.75f, c = a + 2.4f;
    b.ashlar(
        0, 18, -1.1f, 2.6f, [&](float, Builder::Spans& q) { q.push_back(v2(a, c)); }, .46f, .9f, 4, M_STONE_OUT,
        M_STONE_OUT);
    b.ashlar(
        18, 32, -1.1f, 2.1f, [&](float, Builder::Spans& q) { q.push_back(v2(a, c)); }, .46f, .9f, 3, M_STONE_OUT,
        M_STONE_OUT);
    b.ashlar(
        32, 43.4f, -1.0f, 1.6f, [&](float, Builder::Spans& q) { q.push_back(v2(a + .1f, c - .1f)); }, .46f, .9f, 3,
        M_STONE_OUT, M_STONE_OUT);
    b.kind = K_ORNAMENT;
    for (float y : {17.7f, 31.7f, 43.0f}) {
      float w = y < 20 ? 2.6f : y < 33 ? 2.1f : 1.6f;
      b.lineRun(P.cornice, v3(a, y, w), v3(c, y, w), v3(0, 0, 1), v3(0, 1, 0), 1.2f);
      b.lineRun(P.cornice, v3(e > 0 ? c : a, y, -1.1f), v3(e > 0 ? c : a, y, w), v3((float)e, 0, 0), v3(0, 1, 0), 1.2f);
    }
    for (float y : {19.2f, 33.2f}) {
      float w = y < 20 ? 2.1f : 1.6f;
      placeStatue(b, v3((a + c) / 2, y, w + .35f), v3(0, 0, 1), 2.6f, e + 3 + (int)y, true);
      gable(b, v3((a + c) / 2 - .7f, y + 3.1f, 0), v3((a + c) / 2 + .7f, y + 3.1f, 0), 1.9f, w - .05f, w + .7f, .22f);
      for (int g = -1; g <= 1; g += 2) smallColumn(b, v3((a + c) / 2 + g * .62f, y, w + .5f), .075f, y + 3.1f);
      b.box(v3((a + c) / 2 - .75f, y - .35f, w - .05f), v3((a + c) / 2 + .75f, y, w + .75f), .04f);
    }
    when(b, S_TOP, z, 43, 60);
    pinnacle(b, v3((a + c) / 2, 43.7f, .3f), 1.9f, 3.4f, 8.6f);
    for (int k = 0; k < 4; k++)
      pinnacle(b, v3((a + c) / 2 + (k & 1 ? .95f : -.95f), 43.7f, .3f + (k & 2 ? 1.0f : -1.0f)), .5f, 1.9f, 3.2f);
    b.kind = K_BUTTRESS;
  }
  when(b, S_ROOF, z, 41, 56);
  gable(b, v3(-7.7f, yTop + .6f, 0), v3(7.7f, yTop + .6f, 0), 14.6f, -.55f, .35f, .80f);
  b.kind = K_ORNAMENT;
  circleBar(b, P.bar0, v2(0, 45.6f), 1.75f, .40f, .6f);
  foils(b, P.bar1, v2(0, 45.6f), 1.55f, 6, PI / 2, .40f);
  for (int i = -2; i <= 2; i++) { placeStatue(b, v3(i * 1.55f, 41.5f, .72f), v3(0, 0, 1), 1.75f, i + 4, true); }
  placeStatue(b, v3(0, 48.6f, .60f), v3(0, 0, 1), 2.4f, 4, true);
  stringCourse(b, P.cornice, -7.4f, 7.4f, yTop - .1f, .75f, 1);
  b.mat = M_STONE;
  b.pop();
}

static const float DPHI = PI / 7;
static f3 polar(float r, float a) { return v3(XC1 + r * cosf(a), 0, r * sinf(a)); }
static Xf radialFrame(float a) { return frameAt(v3(XC1, 0, 0), v3(-sinf(a), 0, cosf(a)), v3(cosf(a), 0, sinf(a))); }

static void apseSide(Builder& b, int k) {
  const Profiles& P = prof();
  float a0 = -PI / 2 + k * DPHI, a1 = a0 + DPHI, am = (a0 + a1) / 2, z = .02f;
  b.push(radialFrame(a0));
  mainPier(b, z, P.apsePier, P.apseBundle);
  buttress(b, z, true, .60f);
  b.pop();
  f3 p0 = polar(NW, a0), p1 = polar(NW, a1), n = v3(cosf(am), 0, sinf(am));
  BayOpt o;
  o.L = simd_distance(p0, p1);
  o.zone = z;
  o.pier = false;
  o.narrow = true;
  o.tex = k;
  b.push(frameAt(p0 - n * NW, p1 - p0, n));
  sideBay(b, o);
  b.pop();
  // Ambulatory: respond, vault, roof
  b.push(radialFrame(a0));
  b.kind = K_PIER;
  b.mat = M_STONE;
  f3 r = v3(0, 0, AI);
  when(b, S_BASE, z, 0, 1);
  pierBase(b, r, P.respond, 0, 1.0f);
  when(b, S_LOW, z, 0, yCap);
  drums(b, r, P.respond, 1.0f, yCap - .75f, 1.1f);
  capital(b, r, P.respond, yCap - .75f, .75f, .34f, 12);
  b.pop();
  VaultSpec v;
  float ri = WO + .02f, ro = AI - .30f;
  v.c = {polar(ri, a0), polar(ri, a1), polar(ro, a1), polar(ro, a0)};
  v.y0 = yCap;
  v.boss = 14.75f;
  v.diag = &P.aisleDiag;
  v.diagDepth = .42f;
  v.thick = .20f;
  v.bossR = .32f;
  v.ownCentre = true;
  v.centre = polar((ri + ro) / 2 + .35f, am);
  v.e[0] = {3.0f, 14.35f, nullptr, .10f};
  v.e[2] = {.4f, 14.35f, &P.wallRib, .36f};
  v.e[1] = {0, 14.2f, nullptr, .48f};
  v.e[3] = {0, 14.2f, &P.aisleRib, .48f};
  ribVault(b, v, z, S_AVAULT, S_AVAULT);
  when(b, S_TRI, z, 15, 22);
  f3 e0 = polar(AO - .1f, a0), e1 = polar(AO - .1f, a1), t0 = polar(WO + .05f, a0), t1 = polar(WO + .05f, a1);
  e0.y = e1.y = yAisle + .45f;
  t0.y = t1.y = yTri1 - .15f;
  b.kind = K_ROOF;
  lead(b, e0, e1, t0, t1, norm(n * (yTri1 - yAisle) + v3(0, AO - WO, 0)), 6, 4);
  // Chapel opening
  f3 q0 = polar(NW + AW, a0), q1 = polar(NW + AW, a1);
  float H = simd_distance(q0, q1) / 2;
  b.push(frameAt((q0 + q1) / 2, q1 - q0, n));
  Arc2 A(2.32f, yCap, 4.25f);
  std::vector<Opening> op = {{0, A, -1, .46f}};
  b.kind = K_ARCH;
  b.mat = M_STONE;
  when(b, S_ARC, z, yCap, yTri);
  b.archRing(P.arcIn, A, v3(0, 0, .05f), v3(1, 0, 0), v3(0, 1, 0), .46f);
  b.kind = K_WALL;
  when(b, S_LOW, z, 0, yAisle);
  b.ashlar(
      0, yAisle, -.42f, .62f, [&](float y, Builder::Spans& s) { cutSpans(-H, H, op, y, s); }, .45f, .85f, 2, M_STONE,
      M_STONE_OUT);
  for (int e = -1; e <= 1; e += 2) { smallColumn(b, v3(e * 2.36f, 0, .05f), .19f, yCap); }
  b.mat = M_STONE_OUT;
  stringCourse(b, P.cornice, -H, H, yAisle - .05f, .62f, 1);
  b.box(v3(-H, yAisle, -.4f), v3(H, yAisle + .5f, .62f), .01f);
  balustrade(b, v3(-H + .7f, yAisle + .55f, .84f), v3(H - .7f, yAisle + .55f, .84f), v3(0, 0, 1), 1.05f);
  b.mat = M_STONE;
  // Chapel: five sides of a decagon, tall lancets, a small vault and a pointed roof
  const float R = 2.45f, zc = 2.7f, wt = .62f, top = 14.2f;
  std::vector<f3> c = {v3(-R, 0, .62f)};
  for (int i = 0; i <= 5; i++) {
    float a = PI - i * PI / 5;
    c.push_back(v3(R * cosf(a), 0, zc + R * sinf(a)));
  }
  c.push_back(v3(R, 0, .62f));
  for (size_t i = 0; i + 1 < c.size(); i++) {
    f3 d = norm(c[i + 1] - c[i]), nn = v3(-d.z, 0, d.x);
    if (simd_dot(nn, (c[i] + c[i + 1]) / 2 - v3(0, 0, zc - .3f)) < 0) nn = -nn;
    float L = simd_distance(c[i], c[i + 1]);
    bool win = i > 0 && i + 2 < c.size();
    b.push(frameAt(c[i], d, nn));
    Arc2 W(.53f, 10.6f, 1.45f);
    std::vector<Opening> wo;
    if (win) wo.push_back({L / 2, W, 3.9f, .16f});
    b.kind = K_WALL;
    when(b, S_LOW, z, 0, top);
    b.mat = M_STONE;
    b.ashlar(
        0, top, 0, wt, [&](float y, Builder::Spans& s) { cutSpans(0, L, wo, y, s); }, .44f, .80f, 2, M_STONE,
        M_STONE_OUT);
    if (win) {
      b.kind = K_TRACERY;
      openingFrame(b, P.bar1, L / 2, W, 3.9f, wt * .5f, .6f);
      cuspedHead(b, P.bar2, L / 2, W, wt * .5f);
      when(b, S_GLASS, z, 0, 14);
      pane(b, L / 2, W, 3.9f, wt * .5f, G_CHAPEL + (k + (int)i) % 3, .8f);
      when(b, S_LOW, z, 0, top);
    }
    b.mat = M_STONE_OUT;
    b.kind = K_WALL;
    stringCourse(b, P.cornice, -.15f, L + .15f, top - .05f, wt, 1);
    stringCourse(b, P.string, -.1f, L + .1f, 3.3f, wt, 1);
    b.box(v3(-.1f, top, .0f), v3(L + .1f, top + .55f, wt), .01f);
    if (i > 0 && i < c.size() - 1) {
      b.kind = K_BUTTRESS;
      for (int j = 0; j < 28; j++)
        b.box(v3(-.24f, j * .45f, wt - .05f), v3(.24f, (j + 1) * .45f, wt + (j < 14 ? .75f : .50f)), .015f);
      pinnacle(b, v3(0, 12.6f, wt + .22f), .46f, 1.7f, 2.4f);
      smallColumn(b, v3(0, 0, -.05f), .085f, 9.6f);
    }
    b.kind = K_ROOF;
    when(b, S_TRI, z, 14, 20);
    b.pop();
    f3 s0 = c[i] + nn * (wt + .05f), s1 = c[i + 1] + nn * (wt + .05f), ax = v3(0, 19.2f, zc - .35f);
    s0.y = s1.y = top + .55f;
    lead(b, s0, s1, mix(ax, s0, .03f), mix(ax, s1, .03f),
         norm(simd_cross(s1 - s0, ax - s0) *
              (simd_dot(simd_cross(s1 - s0, ax - s0), nn + v3(0, 1, 0)) > 0 ? 1.f : -1.f)),
         2, 5);
    b.mat = M_STONE;
  }
  VaultSpec w;
  w.c.clear();
  w.e.clear();
  for (f3 q : c) w.c.push_back(v3(q.x * .95f, 0, zc + (q.z - zc) * .95f));
  for (size_t i = 0; i < c.size(); i++) {
    bool last = i + 1 == c.size();
    w.e.push_back({3.1f, 13.35f, last ? nullptr : &P.wallRib, .30f, !last});
  }
  w.y0 = 9.6f;
  w.boss = 13.9f;
  w.diag = &P.aisleDiag;
  w.diagDepth = .40f;
  w.thick = .18f;
  w.bossR = .28f;
  w.ownCentre = true;
  w.centre = v3(0, 0, zc - .3f);
  w.course = .26f;
  w.block = .5f;
  ribVault(b, w, z, S_AVAULT, S_AVAULT);
  // Altar of the chapel
  when(b, S_FIT, z, 0, 2);
  b.kind = K_FURNITURE;
  b.mat = M_STONE;
  b.box(v3(-.95f, 0, zc + .7f), v3(.95f, .98f, zc + 1.45f), .03f);
  b.box(v3(-1.05f, .98f, zc + .62f), v3(1.05f, 1.10f, zc + 1.5f), .02f);
  b.pop();
  // Floor of the ambulatory and the chapel
  when(b, S_FLOOR, z, -1, 1);
  b.kind = K_FLOOR;
  int nr = 18, na = 8;
  for (int i = 0; i < nr; i++)
    for (int j = 0; j < na; j++) {
      float r0 = mix(.05f, 14.3f, i / (float)nr), r1 = mix(.05f, 14.3f, (i + 1) / (float)nr),
            g0 = mix(a0, a1, j / (float)na), g1 = mix(a0, a1, (j + 1) / (float)na);
      f3 h[8];
      float y = b.rnd(-.0015f, .0015f);
      for (int q = 0; q < 8; q++) {
        h[q] = polar(q & 1 ? r1 : r0, q & 4 ? g1 : g0);
        h[q].y = q & 2 ? y : -.12f;
      }
      b.mat = (i + j) % 2 ? M_FLOOR : M_FLOOR_DARK;
      b.hexa(h, .004f);
    }
  b.push(frameAt((q0 + q1) / 2, q1 - q0, n));
  b.mat = M_FLOOR;
  for (int i = 0; i < 7; i++)
    for (int j = 0; j < 7; j++) {
      float x = -2.6f + i * .743f, y = -.2f + j * .743f;
      b.mat = (i + j) % 2 ? M_FLOOR : M_FLOOR_DARK;
      b.box(v3(x, -.12f, y), v3(x + .743f, b.rnd(-.0015f, .0015f), y + .743f), .004f);
    }
  b.mat = M_STONE;
  b.pop();
}
static void apseTop(Builder& b) {
  const Profiles& P = prof();
  float z = .02f;
  VaultSpec v;
  v.c.clear();
  v.e.clear();
  for (int k = 0; k <= 7; k++) {
    v.c.push_back(polar(WI - .36f, -PI / 2 + k * DPHI));
    v.noDiag.push_back(k == 0 || k == 7);
    v.e.push_back({7.2f, 37.6f, k < 7 ? &P.wallRib : nullptr, .38f, k < 7});
  }
  v.y0 = ySpr;
  v.boss = 38.25f;
  v.diag = &P.diag;
  v.diagDepth = .52f;
  v.thick = .28f;
  v.bossR = .60f;
  v.course = .30f;
  v.block = .60f;
  v.ownCentre = true;
  v.centre = v3(XC1, 0, 0);
  ribVault(b, v, z, S_RIB, S_WEB);
  b.push(Xf::move(XC1, 0, 0));
  highRib(b, z);
  b.pop();
  when(b, S_ROOF, z, yTop, yRidge);
  for (int k = 0; k < 7; k++) {
    float a0 = -PI / 2 + k * DPHI, a1 = a0 + DPHI, am = (a0 + a1) / 2;
    f3 e0 = polar(7.97f, a0), e1 = polar(7.97f, a1), ap = v3(XC1, yRidge + .1f, 0), n = v3(cosf(am), 0, sinf(am));
    e0.y = e1.y = yTop + .45f;
    b.kind = K_ROOF;
    lead(b, e0, e1, mix(ap, e0, .015f), mix(ap, e1, .015f), norm(n * (yRidge - yTop) + v3(0, 7.8f, 0)), 4, 9);
    b.kind = K_TIMBER;
    b.mat = M_OAK;
    f3 h[8];
    f3 t = norm(simd_cross(v3(0, 1, 0), n));
    for (int q = 0; q < 8; q++)
      h[q] = (q & 1 ? ap - v3(0, .5f, 0) : (e0 + e1) / 2) + t * (q & 2 ? .11f : -.11f) - n * (q & 4 ? .40f : .12f);
    b.hexa(h, .01f);
  }
  // finial of the apse roof
  b.kind = K_ROOF;
  b.mat = M_GOLD;
  b.lathe(v3(XC1, 0, 0),
          {v2(.12f, yRidge), v2(.10f, yRidge + 1.0f), v2(.30f, yRidge + 1.25f), v2(.30f, yRidge + 1.5f),
           v2(.07f, yRidge + 1.75f), v2(.05f, yRidge + 3.0f), v2(.01f, yRidge + 3.2f)},
          12);
  b.mat = M_STONE;
}

void eastEnd(Jobs& J) {
  J.add("east", crossing);
  J.add("east", fleche);
  for (int e = -1; e <= 1; e += 2)
    for (int s = -1; s <= 1; s += 2)
      for (int k = 0; k < 2; k++)
        J.add("east", [=](Builder& b) {
          BayOpt o;
          o.L = AW;
          o.zone = zoneOf(0) + .015f * k;
          o.pier = k == 1;
          o.groundWindow = k == 1;
          o.tex = 3 + k + (e > 0) * 2 + (s > 0) * 4;
          b.push(frameAt(v3(0, 0, s * (NW + k * AW)), v3(0, 0, s), v3(e, 0, 0)));
          sideBay(b, o);
          if (k == 1) flyers(b, o.zone);
          b.pop();
        });
  for (int s = -1; s <= 1; s += 2) {
    for (int k = 0; k < 2; k++)
      J.add("east", [=](Builder& b) {
        float z = zoneOf(0) + .015f * k;
        b.push(frameAt(v3(0, 0, s * (NW + k * AW)), v3(0, 0, s), v3(1, 0, 0)));
        if (k) highRib(b, z);
        highBay(b, AW, z);
        roofBay(b, AW, z);
        b.pop();
        floorBay(b, -WI, WI, s > 0 ? NW + k * AW : -NW - (k + 1) * AW, s > 0 ? NW + (k + 1) * AW : -NW - k * AW, z,
                 k ? 1 : 3);
      });
    J.add("east", [=](Builder& b) {
      b.push(frameAt(v3(0, 0, s * (ZT - .55f)), v3(0, 0, s), v3(1, 0, 0)));
      highRib(b, zoneOf(0) + .03f);
      b.pop();
    });
    J.add("east", [=](Builder& b) { transeptFront(b, s); });
  }
  for (int i = 0; i < CHOIR; i++) {
    float x = XC0 + i * BL, z = zoneOf(x + BL / 2);
    for (int s = -1; s <= 1; s += 2)
      J.add("east", [=](Builder& b) {
        BayOpt o;
        o.zone = z;
        o.pier = i > 0;
        o.tex = 5 + i * 2 + (s > 0);
        b.push(frameAt(v3(x, 0, 0), v3(1, 0, 0), v3(0, 0, s)));
        sideBay(b, o);
        aisleBay(b, o);
        if (i > 0) buttress(b, z);
        b.pop();
      });
    J.add("east", [=](Builder& b) {
      b.push(Xf::move(x, 0, 0));
      if (i) highRib(b, z);
      highBay(b, BL, z);
      roofBay(b, BL, z);
      b.pop();
      floorBay(b, x, x + BL, -NW, NW, z, 1 + (i * 2) % 4);
      floorBay(b, x, x + BL, NW, AI, z, 0);
      floorBay(b, x, x + BL, -AI, -NW, z, 0);
    });
  }
  J.add("east", [](Builder& b) { floorBay(b, -NW, NW, -NW, NW, zoneOf(0), 5); });
  for (int k = 0; k < 7; k++) J.add("east", [=](Builder& b) { apseSide(b, k); });
  J.add("east", [](Builder& b) {
    b.push(radialFrame(PI / 2));
    mainPier(b, .02f, prof().apsePier, prof().apseBundle);
    buttress(b, .02f, true, .60f);
    b.kind = K_PIER;
    f3 r = v3(0, 0, AI);
    when(b, S_LOW, .02f, 0, yCap);
    pierBase(b, r, prof().respond, 0, 1.0f);
    drums(b, r, prof().respond, 1.0f, yCap - .75f, 1.1f);
    capital(b, r, prof().respond, yCap - .75f, .75f, .34f, 12);
    b.pop();
  });
  J.add("east", apseTop);
}
