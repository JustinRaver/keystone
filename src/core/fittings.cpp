// What people brought in: organ, labyrinth, stalls, altar, candle crowns, saints on the piers, pilgrims.
#include "plan.h"
using namespace plan;

static Profile ring12() { return circleProfile(12); }
static void candle(Builder& b, f3 p, float r, float h, float power, int group) {  // wax, wick flame, and its light
  uint8_t km = b.mat;
  b.mat = M_WAX;
  b.lathe(v3(p.x, 0, p.z), {v2(r, p.y), v2(r * .96f, p.y + h * .95f), v2(r * .80f, p.y + h)}, 8);
  b.mat = M_FLAME;
  float f = std::min(.060f, r * 2.6f + .02f);
  b.lathe(
      v3(p.x, 0, p.z),
      {v2(.002f, p.y + h + .006f), v2(f * .16f, p.y + h + .006f + f * .22f), v2(f * .19f, p.y + h + .006f + f * .42f),
       v2(f * .10f, p.y + h + .006f + f * .78f), v2(.001f, p.y + h + .006f + f * 1.2f)},
      6);
  f3 w = b.xf.pt(p + v3(0, h + .05f, 0));
  b.candles.push_back({w, power, b.stones.back().t, group});
  b.mat = km;
}

// ---------------------------------------------------------------- the labyrinth: eleven rings, one path
static const int LAB_IN = 5, LAB_OUT = 7;
static const std::vector<int> LAB_TURN[3] = {{2, 5, 9}, {1, 4, 7, 10}, {2, 6, 9}}, LAB_P0 = {1, 3, 6, 8, 10},
                              LAB_P3 = {1, 3, 5, 8, 10};
int labyrinthRings() {  // walks the path; 44 means that every quarter ring is visited once
  auto has = [](const std::vector<int>& v, int c) { return std::find(v.begin(), v.end(), c) != v.end(); };
  auto turn = [&](const std::vector<int>& v, int c) { return has(v, c) ? c + 1 : has(v, c - 1) ? c - 1 : 0; };
  int c = LAB_IN, q = 0, d = 1, n = 1;
  bool seen[12][4] = {};
  seen[c][q] = true;
  while (n < 60) {
    if (d > 0 && q == 3) {
      if (c == LAB_OUT) return n;
      c = turn(LAB_P3, c);
      d = -1;
    } else if (d < 0 && q == 0) {
      c = turn(LAB_P0, c);
      d = 1;
    } else {
      int t = turn(LAB_TURN[d > 0 ? q : q - 1], c);
      if (t) {
        c = t;
        d = -d;
      } else q += d;
    }
    if (c < 1 || c > 11 || seen[c][q]) return -1;
    seen[c][q] = true;
    n++;
  }
  return -1;
}
static void labyrinth(Builder& b, float cx) {
  // wall between ring c and c + 1
  const float R = 5.72f, r0 = 1.36f, w = (R - r0) / 11, t = .085f, y = .0022f;
  auto rad = [&](int c) { return R - w * c; };
  b.push(Xf::move(cx, 0, 0));
  b.kind = K_FLOOR;
  when(b, S_FLOOR, zoneOf(cx), -1, 1);
  auto sector = [&](float ra, float rb, float a0, float a1, float top, uint8_t m) {
    int n = std::max(1, (int)ceilf((a1 - a0) * rb / .62f));
    b.mat = m;
    for (int i = 0; i < n; i++) {
      float p = mix(a0, a1, i / (float)n), q = mix(a0, a1, (i + 1) / (float)n);
      int sub = std::max(1, (int)ceilf((q - p) / .12f));
      for (int s = 0; s < sub; s++) {
        float u = mix(p, q, s / (float)sub), v = mix(p, q, (s + 1) / (float)sub);
        f3 h[8];
        for (int k = 0; k < 8; k++) {
          float g = k & 4 ? v : u, rr = k & 1 ? rb : ra;
          h[k] = v3(-cosf(g) * rr, k & 2 ? top : -.10f, sinf(g) * rr);
        }
        b.hexa(h, .0015f);
      }
    }
  };
  sector(.02f, r0, 0, 2 * PI, y, M_FLOOR);
  for (int c = 1; c <= 11; c++) sector(rad(c), rad(c - 1), .13f * c, 2 * PI + .13f * c, y, M_FLOOR);
  auto wall = [&](float r, float a0, float a1) {
    if (a1 > a0) sector(r - t / 2, r + t / 2, a0, a1, y + .0008f, M_FLOOR_DARK);
  };
  auto radial = [&](float ra, float rb, float a) {
    float s = sinf(a), c = cosf(a);
    f3 d = v3(-c, 0, s), n = v3(s, 0, c), h[8];
    for (int k = 0; k < 8; k++)
      h[k] = d * (k & 1 ? rb : ra) + n * (k & 4 ? t / 2 : -t / 2) + v3(0, k & 2 ? y + .0009f : -.1f, 0);
    b.mat = M_FLOOR_DARK;
    b.hexa(h, .0015f);
  };
  auto has = [](const std::vector<int>& v, int c) { return std::find(v.begin(), v.end(), c) != v.end(); };
  const float lane = w;
  for (int c = 0; c <= 11; c++) {
    float r = rad(c), gap = (w - t / 2 + .02f) / r, ln = lane / r;
    for (int q = 0; q < 4; q++) {
      // the wall inside each quarter, shortened where the path turns
      float a0 = q * PI / 2, a1 = a0 + PI / 2;
      if (q > 0 && has(LAB_TURN[q - 1], c)) a0 += gap;
      if (q < 3 && has(LAB_TURN[q], c)) a1 -= gap;
      if (q == 0) {
        if (c < LAB_IN) a0 += ln;
        if (has(LAB_P0, c)) a0 += gap;
      }
      if (q == 3) {
        if (c >= LAB_OUT) a1 -= ln;
        if (has(LAB_P3, c)) a1 -= gap;
      }
      wall(r, a0, a1);
    }
  }
  for (int k = 0; k < 3; k++)
    for (int c : LAB_TURN[k]) radial(rad(c + 1), rad(c - 1), (k + 1) * PI / 2);
  radial(r0, R, 0);
  {
    auto edge = [&](float ra, float rb, float side) {
      int n = std::max(1, (int)((rb - ra) / .5f));
      for (int i = 0; i < n; i++) {
        float p = mix(ra, rb, i / (float)n), q = mix(ra, rb, (i + 1) / (float)n), off = lane * side;
        f3 h[8];
        for (int k = 0; k < 8; k++)
          h[k] = v3(-(k & 1 ? q : p), k & 2 ? y + .0009f : -.1f, off + (k & 4 ? t / 2 : -t / 2));
        b.mat = M_FLOOR_DARK;
        b.hexa(h, .0015f);
      }
    };
    edge(rad(LAB_IN - 1), R, 1);
    edge(r0, rad(LAB_OUT), -1);
  }
  for (int i = 0; i < 113; i++) {
    float a = 2 * PI * (i + .5f) / 113;
    if (a < .12f) continue;
    sector(R + t / 2, R + t / 2 + .13f, a - .011f, a + .011f, y, M_FLOOR_DARK);
  }
  for (int i = 0; i < 6; i++) {
    float a = PI / 6 + i * PI / 3;
    f2 c = v2(-cosf(a), sinf(a)) * .80f;
    if (i == 0 || true)
      for (int k = 0; k < 18; k++) {
        float p = a + PI + (k / 18.0f - .5f) * 2 * PI * .80f + PI, q = p + 2 * PI * .80f / 18;
        f3 h[8];
        for (int j = 0; j < 8; j++) {
          float g = j & 4 ? q : p, rr = .40f + (j & 1 ? t / 2 : -t / 2);
          h[j] = v3(c.x - cosf(g) * rr, j & 2 ? y + .0009f : -.1f, c.y + sinf(g) * rr);
        }
        b.mat = M_FLOOR_DARK;
        b.hexa(h, .001f);
      }
  }
  b.mat = M_STONE;
  b.pop();
}

// ---------------------------------------------------------------- organ
static void pipe(Builder& b, f3 c, float r, float y0, float foot, float len) {
  b.mat = M_PIPE;
  b.lathe(v3(c.x, 0, c.z),
          {v2(r * .22f, y0), v2(r * .30f, y0 + .02f), v2(r, y0 + foot), v2(r, y0 + foot + len),
           v2(r * .97f, y0 + foot + len + .004f)},
          r > .07f ? 18 : 12);
  b.mat = M_IRON;
  float my = y0 + foot + r * .25f, mh = r * .62f, mw = r * .62f;
  f3 q[8];
  for (int k = 0; k < 8; k++)
    q[k] = v3(c.x + (k & 1 ? mw : -mw), k & 2 ? my + mh : my, c.z + r * (k & 4 ? .90f : .60f));
  b.hexa(q, .001f);
  b.mat = M_PIPE;
  for (int e = 0; e < 2; e++) {
    float y1 = e ? my + mh : my - r * .9f, h = r * .95f;
    f3 l[8];
    for (int k = 0; k < 8; k++) {
      bool top = k & 2;
      float zz = e ? (top ? .98f : .84f) : (top ? .93f : .99f);
      l[k] = v3(c.x + (k & 1 ? mw : -mw) * (e == (top ? 1 : 0) ? .55f : 1), y1 + (top ? h : 0),
                c.z + r * (zz + (k & 4 ? .06f : -.1f)));
    }
    b.hexa(l, .002f);
  }
}
static void organ(Builder& b) {
  const Profiles& P = prof();
  b.sched(.93f, .965f, 0, 24);
  b.push(frameAt(v3(-68.0f, 0, 0), v3(0, 0, -1), v3(1, 0, 0)));  // x across the nave, z towards the altar
  // Loft: three arches of oak carry the floor
  b.kind = K_FURNITURE;
  b.mat = M_WOOD;
  const float yl = 13.4f, D = 4.4f, W = 6.35f;
  for (int i = 0; i < 14; i++) b.box(v3(-W + i * 2 * W / 14, yl - .22f, 0), v3(-W + (i + 1) * 2 * W / 14, yl, D), .01f);
  b.mat = M_STONE;
  b.kind = K_ARCH;
  Arc2 A(1.85f, 9.6f, 2.5f);
  for (int k = -1; k <= 1; k++) b.archRing(P.arcIn, A, v3(k * 4.2f, 0, D - .75f), v3(1, 0, 0), v3(0, 1, 0), .46f);
  std::vector<Opening> op;
  for (int k = -1; k <= 1; k++) op.push_back({k * 4.2f, A, -1, .46f});
  b.kind = K_WALL;
  b.ashlar(
      9.6f, yl - .22f, D - 1.15f, D - .35f, [&](float v, Builder::Spans& s) { cutSpans(-W, W, op, v, s); }, .42f, .8f,
      1);
  for (int k = 0; k < 4; k++) smallColumn(b, v3((k - 1.5f) * 4.2f, 0, D - .75f), .27f, 9.6f);
  b.kind = K_FURNITURE;
  b.mat = M_WOOD;
  balustrade(b, v3(-W, yl, D - .1f), v3(W, yl, D - .1f), v3(0, 0, 1), 1.05f);
  b.lineRun(P.cornice, v3(-W, yl - .55f, D - .35f), v3(W, yl - .55f, D - .35f), v3(0, 0, 1), v3(0, 1, 0), 1.6f);
  for (int i = 0; i < 12; i++) {
    float u = -W + (i + .5f) * 2 * W / 12;
    b.begin();
    b.mat = M_GOLD;
    crocket(b, v3(u, yl - .75f, D - .30f), v3(0, 0, 1), v3(0, -1, 0), .5f);
    b.mat = M_WOOD;
    b.end();
  }
  // Case: a plinth, towers of pipes, flats between them. The outline sinks in the middle to leave the rose free.
  const float base = yl + 2.3f;
  struct T {
    float u, hw, top, z;
    int n;
    bool round;
  };
  std::vector<T> tw = {{-5.35f, .95f, 23.4f, 1.75f, 7, true},  {-2.35f, .62f, 20.4f, 1.55f, 5, true},
                       {0, .92f, 19.4f, 1.75f, 7, true},       {2.35f, .62f, 20.4f, 1.55f, 5, true},
                       {5.35f, .95f, 23.4f, 1.75f, 7, true},   {-3.70f, .72f, 20.0f, 1.35f, 9, false},
                       {-1.32f, .42f, 18.6f, 1.35f, 7, false}, {1.32f, .42f, 18.6f, 1.35f, 7, false},
                       {3.70f, .72f, 20.0f, 1.35f, 9, false}};
  b.mat = M_WOOD;
  for (int i = 0; i < 12; i++) {
    float u = -6.3f + i * 1.05f;
    b.box(v3(u, yl, .5f), v3(u + 1.05f, base, 1.45f), .02f);
    b.box(v3(u + .14f, yl + .25f, 1.44f), v3(u + .91f, base - .35f, 1.49f), .03f);
    Arc2 q(.36f, base - .95f, .42f);
    b.archRing(P.bar2, q, v3(u + .525f, 0, 1.50f), v3(1, 0, 0), v3(0, 1, 0), .6f);
  }
  b.lineRun(P.cornice, v3(-6.35f, base - .22f, 1.45f), v3(6.35f, base - .22f, 1.45f), v3(0, 0, 1), v3(0, 1, 0), 1.4f);
  for (const T& t : tw) {
    float y0 = base + .15f, h = t.top - y0;
    b.mat = M_WOOD;
    for (int e = -1; e <= 1; e += 2) {
      b.box(v3(t.u + e * t.hw - .06f, y0 - .1f, .6f), v3(t.u + e * t.hw + .06f, t.top + .35f, 1.45f), .01f);
      if (t.round) pinnacle(b, v3(t.u + e * t.hw, t.top + .3f, 1.40f), .19f, .5f, 1.1f);
    }
    b.box(v3(t.u - t.hw, y0 - .1f, .55f), v3(t.u + t.hw, t.top + .2f, .70f), .01f);
    if (t.round) {
      float rr = t.hw * .98f;
      auto half = [&](float y, float off, float hh) {
        b.begin();
        Profile C = circleProfile(28);
        b.loft(C, {{{v3(t.u, y, 1.42f), v3(1, 0, 0), v3(0, 0, -1), v3(0, 1, 0)}, 0, rr + off},
                   {{v3(t.u, y + hh, 1.42f), v3(1, 0, 0), v3(0, 0, -1), v3(0, 1, 0)}, 0, rr + off + .05f}});
        b.end();
      };
      half(y0 - .30f, -.12f, .18f);
      half(y0 - .12f, .03f, .14f);
      half(t.top + .02f, .02f, .16f);
      half(t.top + .18f, .08f, .10f);
      b.mat = M_GOLD;
      for (int i = 0; i < 11; i++) {
        float a = PI * (i + .5f) / 11;
        f3 d = v3(cosf(a), 0, sinf(a));
        b.begin();
        crocket(b, v3(t.u, t.top + .24f, 1.42f) + d * (rr + .08f), d, v3(0, 1, 0), .42f);
        crocket(b, v3(t.u, y0 - .30f, 1.42f) + d * (rr - .16f), d, v3(0, -1, 0), .36f);
        b.end();
      }
      for (int i = 0; i < t.n; i++) {
        float a = PI * (i + .5f) / t.n, r = rr * sinf(PI / t.n / 2) * .93f,
              c = fabsf(i - (t.n - 1) / 2.0f) / ((t.n - 1) / 2.0f), foot = .55f + .28f * (1 - c);
        pipe(b, v3(t.u + cosf(a) * (rr - r), 0, 1.42f + sinf(a) * (rr - r)), r, y0 + .03f, foot,
             h - foot - .10f - .55f * c * c);
      }
    } else {
      for (int i = 0; i < t.n; i++) {
        float w = 2 * t.hw / t.n, r = w * .455f, c = (i - (t.n - 1) / 2.0f) / ((t.n - 1) / 2.0f),
              foot = .50f + .25f * fabsf(c);
        pipe(b, v3(t.u - t.hw + w * (i + .5f), 0, 1.36f), r, y0 + .03f, foot,
             (h - foot) * (.74f + .20f * c * (t.u < 0 ? -1 : 1)));
      }
      b.mat = M_GOLD;
      for (int i = 0; i < 6; i++) {
        float k = (i + .5f) / 6;
        b.begin();
        f3 p = v3(t.u - t.hw + 2 * t.hw * k, t.top - .15f, 1.42f);
        crocket(b, p, v3(0, 0, 1), v3(0, -1, 0), .55f);
        crocket(b, p + v3(0, .02f, 0), v3(0, 0, 1), v3(0, 1, 0), .35f);
        b.end();
      }
      b.mat = M_WOOD;
      b.lineRun(P.cornice, v3(t.u - t.hw, t.top, 1.38f), v3(t.u + t.hw, t.top, 1.38f), v3(0, 0, 1), v3(0, 1, 0), 2);
    }
  }
  // Small organ on the balustrade, player's bench, angels with trumpets
  b.mat = M_WOOD;
  b.box(v3(-1.5f, yl - .5f, D - .15f), v3(1.5f, yl + .35f, D + .75f), .03f);
  for (int e = -1; e <= 1; e += 2)
    b.box(v3(e * 1.5f - .06f, yl + .35f, D - .1f), v3(e * 1.5f + .06f, yl + 2.35f, D + .7f), .01f);
  b.box(v3(-1.5f, yl + .3f, D - .15f), v3(1.5f, yl + 2.35f, D - .02f), .01f);
  b.lineRun(P.cornice, v3(-1.55f, yl + 2.30f, D + .55f), v3(1.55f, yl + 2.30f, D + .55f), v3(0, 0, 1), v3(0, 1, 0),
            1.2f);
  for (int i = 0; i < 17; i++) {
    float c = (i - 8) / 8.0f;
    pipe(b, v3(c * 1.36f, 0, D + .55f - .25f * (1 - c * c) * -1), .072f, yl + .38f, .30f,
         1.42f - .55f * (1 - fabsf(c)));
  }
  b.mat = M_GOLD;
  for (int e = -1; e <= 1; e += 2) placeStatue(b, v3(e * 5.35f, 23.85f, 1.6f), v3(-e * .3f, 0, 1), 1.55f, 7, true);
  b.mat = M_STONE;
  b.pop();
}

// ---------------------------------------------------------------- light, seats, altar
static void crown(Builder& b, float x, float y, float r, int n, float top, float t0) {
  // an iron ring of candles on a long chain
  b.kind = K_FURNITURE;
  b.mat = M_IRON;
  b.sched(t0, t0 + .004f, y, y + 1);
  static const Profile H = rectProfile(.035f, .16f);
  b.ribArc(
      H,
      [&](float t) {
        float a = t * 2 * PI;
        Frame f;
        f.o = v3(x + cosf(a) * r, y, sinf(a) * r);
        f.t = v3(-sinf(a), 0, cosf(a));
        f.a = v3(cosf(a), 0, sinf(a));
        f.b = v3(0, 1, 0);
        return f;
      },
      2 * PI * r, 2 * PI * r / 8, 8);
  b.begin();
  for (int i = 0; i < 4; i++) {
    float a = i * PI / 2 + PI / 4;
    f3 p = v3(x + cosf(a) * r, y + .08f, sinf(a) * r);
    b.tube({p, v3(x, y + 2.6f, 0)}, {v2(.014, .014), v2(.014, .014)}, 5, v3(0, 1, 0));
  }
  b.tube({v3(x, y + 2.55f, 0), v3(x, top, 0)}, {v2(.016, .016), v2(.016, .016)}, 5, v3(1, 0, 0));
  b.end();
  for (int i = 0; i < n; i++) {
    float a = 2 * PI * (i + .5f) / n;
    f3 p = v3(x + cosf(a) * r, y + .10f, sinf(a) * r);
    b.mat = M_IRON;
    b.lathe(v3(p.x, 0, p.z),
            {v2(.012f, p.y - .02f), v2(.055f, p.y + .02f), v2(.060f, p.y + .035f), v2(.022f, p.y + .036f)}, 8);
    candle(b, p + v3(0, .035f, 0), .017f, .20f, 1, 1);
  }
  b.mat = M_GOLD;
  for (int i = 0; i < 8; i++) {
    float a = 2 * PI * i / 8;
    f3 d = v3(cosf(a), 0, sinf(a));
    b.begin();
    crocket(b, v3(x, y - .06f, 0) + d * (r + .02f), d, v3(0, -1, 0), .24f);
    b.end();
  }
}
static void standing(Builder& b, f3 p, float h, float size, int group) {  // tall candlestick
  b.mat = group == 2 ? M_GOLD : M_IRON;
  float y = p.y;
  b.lathe(
      v3(p.x, 0, p.z),
      {v2(.17f * size, y), v2(.17f * size, y + .03f), v2(.10f * size, y + .07f), v2(.035f * size, y + .12f),
       v2(.026f * size, y + h * .45f), v2(.052f * size, y + h * .48f), v2(.026f * size, y + h * .51f),
       v2(.024f * size, y + h - .10f), v2(.085f * size, y + h - .03f), v2(.09f * size, y + h), v2(.03f, y + h + .002f)},
      14);
  candle(b, v3(p.x, y + h, p.z), .030f * size, .55f * size, 2.2f, group);
}
static void stalls(Builder& b, int s) {
  const Profiles& P = prof();
  b.sched(.35f, .375f, 0, 9);
  b.kind = K_FURNITURE;
  b.push(frameAt(v3(0, 0, 0), v3(1, 0, 0), v3(0, 0, s)));
  const float x0 = 9.4f, n = 20, w = .74f, zb = 5.55f;
  for (int i = 0; i < n; i++) {
    float x = x0 + i * w, m = x + w / 2;
    b.mat = M_WOOD;
    b.box(v3(x, .45f, zb), v3(x + w, 5.2f, zb + .10f), .012f);
    b.box(v3(x + .05f, .72f, zb - .46f), v3(x + w - .05f, .79f, zb), .015f);
    b.box(v3(x, 0, zb - 1.0f), v3(x + w, .28f, zb + .1f), .01f);
    b.box(v3(x - .035f, .28f, zb - .55f), v3(x + .035f, 1.28f, zb), .02f);
    b.lathe(v3(x, 0, zb - .56f),
            {v2(.03f, .28f), v2(.05f, .5f), v2(.03f, .75f), v2(.06f, 1.05f), v2(.075f, 1.26f), v2(.05f, 1.32f)}, 10);
    b.box(v3(x, 1.28f, zb - .40f), v3(x + w, 1.35f, zb + .02f), .015f);
    Arc2 A(w / 2 - .05f, 3.6f, .62f);
    b.archRing(P.bar2, A, v3(m, 0, zb - .03f), v3(1, 0, 0), v3(0, 1, 0), .5f);
    cuspedHead(b, P.bar2, m, A, zb - .03f);
    smallColumn(b, v3(x, 1.35f, zb - .05f), .032f, 3.6f, false);
    b.box(v3(x, 4.35f, zb - .62f), v3(x + w, 4.45f, zb + .1f), .01f);
    b.push(frameAt(v3(m, 0, zb - .62f), v3(-1, 0, 0), v3(0, 0, -1)));
    Arc2 G(w / 2 - .04f, 4.42f, .50f);
    b.archRing(P.bar2, G, v3(0, 0, .02f), v3(1, 0, 0), v3(0, 1, 0), .5f);
    gable(b, v3(-w / 2, 4.55f, 0), v3(w / 2, 4.55f, 0), 1.35f, -.02f, .06f, .13f);
    b.pop();
    if (i % 2 == 0) pinnacle(b, v3(x, 4.45f, zb - .58f), .10f, .55f, .95f);
    b.mat = M_GOLD;
    if (i % 2) placeStatue(b, v3(m, 5.28f, zb + .03f), v3(0, 0, -1), .85f, i / 2, false);
    b.mat = M_WOOD;
    if (i < n - 2) {
      b.box(v3(x + .02f, 0, zb - 1.72f), v3(x + w - .02f, .86f, zb - 1.62f), .02f);
      b.box(v3(x, .84f, zb - 1.95f), v3(x + w, .91f, zb - 1.58f), .015f);
      Arc2 F(w / 2 - .08f, .52f, .24f);
      b.push(frameAt(v3(m, 0, zb - 1.73f), v3(-1, 0, 0), v3(0, 0, -1)));
      b.archRing(P.bar2, F, v3(0, 0, .0f), v3(1, 0, 0), v3(0, 1, 0), .5f);
      b.pop();
    }
    if (i % 3 == 1 && i < n - 2) {
      b.mat = M_IRON;
      b.lathe(v3(m, 0, zb - 1.78f), {v2(.06f, .912f), v2(.02f, .95f), v2(.02f, 1.05f), v2(.05f, 1.08f)}, 8);
      candle(b, v3(m, 1.08f, zb - 1.78f), .016f, .22f, .8f, 1);
    }
  }
  b.mat = M_STONE;
  b.pop();
}
static void sanctuary(Builder& b) {
  const Profiles& P = prof();
  b.kind = K_FURNITURE;
  b.sched(.352f, .368f, 0, 9);
  // Raised floor of the choir and three steps to the altar
  b.mat = M_FLOOR;
  float X[3] = {25.2f, 25.7f, 26.2f};
  for (int s = 0; s < 3; s++)
    for (int i = 0; i < 14; i++) {
      float z0 = -4.9f + .25f * s, z1 = -z0;
      float a = mix(z0, z1, i / 14.0f), c = mix(z0, z1, (i + 1) / 14.0f);
      b.box(v3(X[s], s * .16f, a), v3(s < 2 ? X[s + 1] + .02f : 26.8f, (s + 1) * .16f, c), .012f);
    }
  for (int i = 0; i < 10; i++)
    for (int j = 0; j < 12; j++) {
      float x = 26.8f + i * .66f, z = -4.4f + j * .7333f, r = simd_length(v2(std::max(0.f, x + .3f - XC1), z + .37f));
      if (r > 4.55f) continue;
      b.mat = (i + j) & 1 ? M_FLOOR : M_FLOOR_DARK;
      b.box(v3(x, 0, z), v3(x + .66f, .48f + b.rnd(-.001f, .001f), z + .7333f), .005f);
    }
  // Altar
  const float y = .48f, ax = 29.2f;
  b.mat = M_STONE;
  b.box(v3(ax - .1f, y, -2.0f), v3(ax + 1.1f, y + .95f, 2.0f), .03f);
  for (int i = 0; i < 7; i++) {
    b.push(frameAt(v3(ax - .11f, 0, -1.71f + i * .57f), v3(0, 0, 1), v3(-1, 0, 0)));
    Arc2 A(.22f, y + .55f, .26f);
    b.archRing(P.bar2, A, v3(0, 0, .01f), v3(1, 0, 0), v3(0, 1, 0), .4f);
    b.mat = M_GOLD;
    placeStatue(b, v3(0, y + .10f, .03f), v3(0, 0, 1), .62f, i, true);
    b.mat = M_STONE;
    b.pop();
  }
  b.mat = M_WAX;
  b.box(v3(ax - .22f, y + .95f, -2.12f), v3(ax + 1.15f, y + 1.01f, 2.12f), .015f);
  b.box(v3(ax - .235f, y + .55f, -2.13f), v3(ax - .215f, y + 1.0f, 2.13f), .004f);
  // Golden shrine behind the altar
  b.push(frameAt(v3(ax + 1.75f, 0, 0), v3(0, 0, 1), v3(-1, 0, 0)));
  b.mat = M_STONE;
  b.box(v3(-2.1f, y, -.45f), v3(2.1f, y + 1.35f, .40f), .03f);
  b.mat = M_GOLD;
  for (int k = -2; k <= 2; k++) {
    float hw = k ? .40f : .56f,
          u = k * .86f + (k > 0   ? .10f
                          : k < 0 ? -.10f
                                  : 0),
          yb = y + 1.35f, h = k ? 1.75f : 2.45f;
    b.box(v3(u - hw, yb, -.40f), v3(u + hw, yb + h, -.12f), .015f);
    Arc2 A(hw - .07f, yb + h - .42f, hw * 1.15f);
    b.archRing(P.bar2, A, v3(u, 0, -.06f), v3(1, 0, 0), v3(0, 1, 0), .4f);
    cuspedHead(b, P.bar2, u, A, -.06f);
    gable(b, v3(u - hw, yb + h, 0), v3(u + hw, yb + h, 0), hw * 2.7f, -.30f, .0f, .17f);
    placeStatue(b, v3(u, yb + .10f, .12f), v3(0, 0, 1), h * .78f, k ? k + 3 : 4, true);
    for (int e = -1; e <= 1; e += 2) {
      smallColumn(b, v3(u + e * (hw - .02f), yb, .02f), .035f, yb + h - .1f);
      pinnacle(b, v3(u + e * hw, yb + h - .1f, -.14f), .11f, .5f, 1.1f);
    }
  }
  b.pop();
  for (int e = -1; e <= 1; e += 2)
    for (int i = 0; i < 3; i++) {
      b.mat = M_GOLD;
      f3 p = v3(ax + .85f, y + 1.01f, e * (.62f + i * .55f));
      b.lathe(v3(p.x, 0, p.z),
              {v2(.085f, p.y), v2(.08f, p.y + .02f), v2(.022f, p.y + .07f), v2(.020f, p.y + .25f), v2(.04f, p.y + .28f),
               v2(.018f, p.y + .31f), v2(.018f, p.y + .48f), v2(.055f, p.y + .52f)},
              12);
      candle(b, p + v3(0, .52f, 0), .020f, .42f, 1.6f, 2);
    }
  b.mat = M_GOLD;
  {
    f3 c = v3(ax + .85f, y + 1.01f, 0);
    b.lathe(v3(c.x, 0, c.z), {v2(.12f, c.y), v2(.11f, c.y + .03f), v2(.025f, c.y + .10f), v2(.022f, c.y + .40f)}, 12);
    b.box(c + v3(-.018f, .38f, -.022f), c + v3(.018f, 1.18f, .022f), .005f);
    b.box(c + v3(-.017f, .82f, -.24f), c + v3(.017f, .87f, .24f), .005f);
  }
  for (int e = -1; e <= 1; e += 2) {
    standing(b, v3(27.4f, y, e * 3.1f), 1.75f, 1.5f, 2);
    standing(b, v3(24.9f, 0, e * 3.9f), 1.9f, 1.4f, 2);
  }
  // Sanctuary lamp
  b.mat = M_IRON;
  b.begin();
  b.tube({v3(28.2f, 6.2f, 0), v3(28.2f, 38.0f, 0)}, {v2(.012, .012), v2(.012, .012)}, 5, v3(1, 0, 0));
  b.end();
  b.mat = M_GOLD;
  b.lathe(v3(28.2f, 0, 0), {v2(.02f, 5.35f), v2(.11f, 5.42f), v2(.17f, 5.60f), v2(.16f, 5.72f), v2(.18f, 5.74f)}, 16);
  candle(b, v3(28.2f, 5.70f, 0), .05f, .08f, 2, 2);
  b.mat = M_STONE;
}
static void pulpit(Builder& b, f3 c) {
  const Profiles& P = prof();
  b.kind = K_FURNITURE;
  b.sched(.90f, .925f, 0, 9);
  b.push(Xf::move(c.x, 0, c.z));
  b.mat = M_WOOD;
  b.lathe(
      v3(0, 0, 0),
      {v2(.5f, 0), v2(.48f, .12f), v2(.22f, .22f), v2(.20f, 1.5f), v2(.30f, 1.9f), v2(.95f, 2.35f), v2(1.0f, 2.45f)}, 8,
      true);
  b.lathe(v3(0, 0, 0), {v2(.93f, 2.45f), v2(.93f, 3.45f)}, 8, true);
  b.lathe(v3(0, 0, 0), {v2(1.02f, 3.45f), v2(1.04f, 3.55f)}, 8, true);
  for (int i = 0; i < 8; i++) {
    float a = PI / 8 + i * PI / 4;
    f3 d = v3(cosf(a), 0, sinf(a));
    b.push(frameAt(d * .87f, v3(-d.z, 0, d.x), d));
    Arc2 A(.27f, 3.0f, .34f);
    b.archRing(P.bar2, A, v3(0, 0, .03f), v3(1, 0, 0), v3(0, 1, 0), .4f);
    placeStatue(b, v3(0, 2.52f, .08f), v3(0, 0, 1), .72f, i, true);
    b.pop();
    f3 e = v3(cosf(a + PI / 8), 0, sinf(a + PI / 8));
    smallColumn(b, e * .97f + v3(0, 2.45f, 0), .035f, 3.45f);
  }
  b.lathe(v3(0, 0, 0), {v2(1.15f, 5.3f), v2(1.25f, 5.45f), v2(1.25f, 5.55f)}, 8, true);
  for (int i = 0; i < 8; i++) {
    float a = PI / 8 + i * PI / 4;
    f3 d = v3(cosf(a), 0, sinf(a));
    b.push(frameAt(d * 1.12f, v3(-d.z, 0, d.x), d));
    gable(b, v3(-.46f, 5.5f, 0), v3(.46f, 5.5f, 0), 1.0f, -.03f, .05f, .14f);
    b.pop();
    f3 e = v3(cosf(a + PI / 8), 0, sinf(a + PI / 8));
    pinnacle(b, e * 1.16f + v3(0, 5.5f, 0), .11f, .45f, .9f);
  }
  for (int k = 0; k < 5; k++)
    b.lathe(
        v3(0, 0, 0),
        {v2(mix(.8f, .06f, k / 5.0f), 5.55f + k * .55f), v2(mix(.8f, .06f, (k + 1) / 5.0f), 5.55f + (k + 1) * .55f)}, 8,
        true);
  b.box(v3(-.10f, 3.5f, .85f), v3(.10f, 5.4f, .95f), .01f);
  // Winding stair
  for (int i = 0; i < 11; i++) {
    float a = 1.1f + i * .21f;
    f3 d = v3(cosf(a), 0, sinf(a)), t = v3(-d.z, 0, d.x), h[8];
    for (int k = 0; k < 8; k++)
      h[k] = d * (k & 1 ? 1.95f : 1.0f) + t * (k & 4 ? .20f : -.20f) + v3(0, .22f * i + (k & 2 ? .22f : .12f), 0);
    b.hexa(h, .01f);
    b.lathe(d * 1.92f, {v2(.022f, .22f * i + .2f), v2(.022f, .22f * i + 1.15f)}, 6);
  }
  b.mat = M_STONE;
  b.pop();
}
static void pierSaint(Builder& b, f3 at, f3 face, int kind, float zone) {
  // a figure on a corbel under a canopy, half way up a pier
  when(b, S_TRI, zone, 5, 9);
  b.kind = K_ORNAMENT;
  b.push(frameAt(at, simd_cross(v3(0, 1, 0), face), face));
  b.mat = M_CARVED;
  b.lathe(v3(0, 0, 0), {v2(.06f, 5.05f), v2(.16f, 5.25f), v2(.30f, 5.55f), v2(.36f, 5.62f), v2(.36f, 5.74f)}, 12);
  b.begin();
  for (int i = 0; i < 7; i++) {
    float a = PI * i / 6;
    f3 d = v3(cosf(a), 0, sinf(a));
    crocket(b, v3(0, 5.36f, 0) + d * .17f, d, v3(0, 1, 0), .30f);
  }
  b.end();
  placeStatue(b, v3(0, 5.80f, 0), v3(0, 0, 1), 2.0f, kind, true);
  b.mat = M_STONE;
  for (int i = 0; i < 3; i++) {
    float a = (i - 1) * 1.05f;
    f3 d = v3(sinf(a), 0, cosf(a));
    b.push(frameAt(d * .24f, v3(d.z, 0, -d.x), d));
    gable(b, v3(-.27f, 8.02f, 0), v3(.27f, 8.02f, 0), .66f, .02f, .12f, .12f);
    b.pop();
  }
  b.lathe(v3(0, 0, 0), {v2(.34f, 8.02f), v2(.36f, 8.10f), v2(.24f, 8.30f)}, 6, true);
  pinnacle(b, v3(0, 8.3f, 0), .24f, .55f, 1.15f);
  b.pop();
}

void fittings(Jobs& J) {
  J.add("fit", [](Builder& b) { labyrinth(b, XN0 - 4.5f * BL); });
  J.add("fit", organ);
  J.add("fit", [](Builder& b) { stalls(b, 1); });
  J.add("fit", [](Builder& b) { stalls(b, -1); });
  J.add("fit", sanctuary);
  J.add("fit", [](Builder& b) { pulpit(b, v3(XN0 - 2 * BL + .1f, 0, NW - 2.45f)); });
  J.add("fit", [](Builder& b) {
    for (int i = 0; i < NAVE - 1; i++)
      crown(b, XN0 - (i + .5f) * BL, 8.2f, 1.75f, 18, 38.2f, .905f - .006f * (NAVE - i));
    crown(b, 0, 9.0f, 2.6f, 30, 39.2f, .90f);
    crown(b, 14.6f, 8.2f, 1.6f, 16, 38.2f, .37f);
    crown(b, 22.0f, 8.2f, 1.6f, 16, 38.2f, .365f);
    for (int s = -1; s <= 1; s += 2) crown(b, 0, 9.0f, .01f, 0, 9.1f, .9f), b.sched(.90f, .91f, 0, 3);
    // Votive lights before the mother and child, at the crossing
    b.kind = K_FURNITURE;
    f3 c = v3(-NW + .4f, 0, NW - 2.35f);
    b.mat = M_STONE;
    b.lathe(v3(c.x, 0, c.z),
            {v2(.42f, 0), v2(.40f, .1f), v2(.26f, .2f), v2(.25f, 1.05f), v2(.40f, 1.18f), v2(.42f, 1.30f)}, 8, true);
    placeStatue(b, v3(c.x, 1.34f, c.z), norm(v3(-1, 0, -.6f)), 1.75f, 4, true);
    b.mat = M_IRON;
    for (int r = 0; r < 4; r++)
      for (int i = 0; i < 9 + r * 2; i++) {
        float a = 2.2f + (i / (8.0f + r * 2) - .5f) * 1.7f + PI / 2, R = 1.05f + r * .24f;
        f3 p = v3(c.x + cosf(a) * R, 1.05f - r * .13f, c.z + sinf(a) * R);
        b.mat = M_IRON;
        b.lathe(v3(p.x, 0, p.z), {v2(.008f, .02f), v2(.008f, p.y - .02f), v2(.035f, p.y), v2(.035f, p.y + .012f)}, 6);
        if (b.rnd() < .82f) candle(b, p + v3(0, .01f, 0), .013f, b.rnd(.05f, .20f), .55f, 3);
      }
  });
  J.add("fit", [](Builder& b) {
    int k = 0;
    for (int i = 0; i < NAVE - 1; i++)
      for (int s = -1; s <= 1; s += 2) {
        float x = XN0 - (i + 1) * BL;
        pierSaint(b, v3(x, 0, s * (NW - 1.62f)), v3(0, 0, -s), k++, zoneOf(x));
      }
    for (int i = 1; i < CHOIR; i++)
      for (int s = -1; s <= 1; s += 2) {
        float x = XC0 + i * BL;
        pierSaint(b, v3(x, 0, s * (NW - 1.62f)), v3(0, 0, -s), k++, zoneOf(x));
      }
    for (int i = 0; i < 4; i++) {
      f3 p = v3(i & 1 ? 1 : -1, 0, i & 2 ? 1 : -1);
      f3 d = norm(-p);
      pierSaint(b, p * NW + d * 2.05f, d, k++, zoneOf(0));
    }
  });
  J.add("fit", [](Builder& b) {  // people
    b.kind = K_FURNITURE;
    b.sched(.955f, .985f, 0, 3);
    b.mat = M_CLOTH;
    struct Q {
      float x, z, a;
      int k;
      float h;
    };
    const Q q[] = {{-46.0f, 2.2f, 1.5f, 0, 1.72f},  {-45.2f, 3.0f, 1.7f, 1, 1.63f},  {-40.5f, -.35f, 1.57f, 2, 1.70f},
                   {-33.2f, -3.6f, 1.2f, 0, 1.78f}, {-32.4f, -3.0f, 1.3f, 3, 1.18f}, {-29.0f, 4.3f, 1.8f, 1, 1.66f},
                   {-22.5f, 1.2f, 1.57f, 2, 1.74f}, {-21.6f, 2.0f, 1.57f, 3, 1.68f}, {-14.2f, -1.6f, 1.57f, 0, 1.70f},
                   {-9.6f, 3.6f, .9f, 4, 1.10f},    {-9.0f, 2.8f, .8f, 4, 1.12f},    {-10.2f, 3.1f, .9f, 1, 1.69f},
                   {-12.8f, -4.8f, 1.6f, 2, 1.75f}, {-52.0f, -4.2f, 1.6f, 0, 1.77f}, {-51.0f, -4.6f, 1.5f, 1, 1.62f},
                   {3.0f, -2.2f, 1.57f, 2, 1.71f},  {27.9f, .9f, 1.57f, 3, 1.74f},   {-36.0f, 5.0f, 1.0f, 3, 1.67f},
                   {-56.0f, 1.0f, 1.57f, 1, 1.73f}, {-26.0f, -5.1f, 2.2f, 0, 1.70f}, {-3.0f, 14.0f, 3.1f, 2, 1.70f},
                   {2.0f, -15.0f, .1f, 1, 1.66f}};
    for (const Q& p : q) person(b, v3(p.x, p.x > 26 ? .48f : 0, p.z), v3(sinf(p.a), 0, cosf(p.a)), p.h, p.k);
  });
}
