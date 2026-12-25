#include "plan.h"
using namespace plan;

void when(Builder& b, Stage s, float zone, float y0, float y1) {
  static const float T[][2] = {{0.000f, 0.015f}, {0.010f, 0.075f}, {0.070f, 0.090f}, {0.092f, 0.125f},
                               {0.088f, 0.135f}, {0.130f, 0.215f}, {0.012f, 0.190f}, {0.185f, 0.212f},
                               {0.212f, 0.230f}, {0.228f, 0.262f}, {0.248f, 0.272f}, {0.265f, 0.315f},
                               {0.312f, 0.335f}, {0.325f, 0.345f}, {0.345f, 0.360f}};
  float o = 0.012f + zone * 0.52f;
  b.sched(o + T[s][0], o + T[s][1], y0, y1);
}

// ---------------------------------------------------------------- mouldings
static std::vector<f2> cat(std::initializer_list<std::vector<f2>> l) {
  std::vector<f2> o;
  for (auto& a : l) o.insert(o.end(), a.begin(), a.end());
  return o;
}
const Profiles& prof() {
  static const Profiles P = [] {
    Profiles q;
    q.arcIn = mirrored(cat({{v2(0, .06), v2(.20, .06), v2(.235, .12)},
                            arcPts(v2(.365, .125), .12, -150, 50, 8),
                            {v2(.40, .26), v2(.49, .30), v2(.49, .46), v2(0, .46)}}));
    q.arcOut = mirrored(cat({{v2(0, .10), v2(.47, .10), v2(.505, .16)},
                             arcPts(v2(.655, .125), .118, -150, 45, 8),
                             {v2(.70, .28), v2(.78, .32), v2(.78, .48), v2(0, .48)}}));
    q.diag = mirrored(cat({arcPts(v2(0, .125), .125, -90, 15, 6),
                           {v2(.112, .20)},
                           arcPts(v2(.158, .285), .078, -65, 75, 5),
                           {v2(.215, .39), v2(.215, .52), v2(0, .52)}}));
    q.trans = mirrored(cat({{v2(0, .05), v2(.10, .05), v2(.135, .11)},
                            arcPts(v2(.255, .13), .118, -150, 45, 8),
                            {v2(.30, .27)},
                            arcPts(v2(.335, .36), .058, -75, 80, 4),
                            {v2(.37, .46), v2(.37, .66), v2(0, .66)}}));
    q.wallRib =
        mirrored(cat({arcPts(v2(0, .10), .10, -90, 25, 5), {v2(.085, .18), v2(.17, .22), v2(.17, .40), v2(0, .40)}}));
    q.aisleRib = mirrored(cat({{v2(0, .04), v2(.07, .04), v2(.10, .09)},
                               arcPts(v2(.195, .10), .095, -150, 45, 6),
                               {v2(.25, .24), v2(.29, .28), v2(.29, .48), v2(0, .48)}}));
    q.aisleDiag = mirrored(cat({arcPts(v2(0, .10), .10, -90, 20, 5),
                                {v2(.09, .165)},
                                arcPts(v2(.13, .235), .062, -65, 75, 4),
                                {v2(.18, .32), v2(.18, .42), v2(0, .42)}}));
    q.great = mirrored(cat({{v2(0, .06), v2(.24, .06), v2(.28, .13)},
                            arcPts(v2(.44, .16), .15, -150, 45, 8),
                            {v2(.49, .34)},
                            arcPts(v2(.60, .42), .10, -100, 60, 6),
                            {v2(.68, .56), v2(.75, .62), v2(.75, .92), v2(0, .92)}}));
    // String courses: x out of the wall, y up
    q.string =
        makeProfile(cat({{v2(-.12, 0), v2(.02, 0)},
                         arcPts(v2(.02, .10), .06, -80, 30, 3),
                         {v2(.12, .15), v2(.22, .19), v2(.24, .22), v2(.24, .28), v2(.05, .36), v2(-.12, .38)}}));
    q.sill = makeProfile({v2(-.9f, 0), v2(.06f, 0), v2(.14f, .06f), v2(.16f, .14f), v2(.10f, .20f), v2(-.9f, .72f)});
    q.cornice = makeProfile(cat({{v2(-.3, 0), v2(.02, 0), v2(.06, .10)},
                                 arcPts(v2(.30, .12), .24, 180, 110, 5),
                                 {v2(.30, .40), v2(.44, .44), v2(.48, .52), v2(.48, .62), v2(-.3, .72)}}));
    q.coping = mirrored({v2(0, 0), v2(.40, 0), v2(.44, .05), v2(.44, .12), v2(.12, .34), v2(.07, .42), v2(0, .45)});
    auto bar = [](float w, float d, float r) {
      return makeProfile(
          cat({arcPts(v2(0, -d / 2 + r), r, -160, -20, 5),
               {v2(w * .34f, -d * .22f), v2(w / 2, -d * .12f), v2(w / 2, d * .12f), v2(w * .34f, d * .22f)},
               arcPts(v2(0, d / 2 - r), r, 20, 160, 5),
               {v2(-w * .34f, d * .22f), v2(-w / 2, d * .12f), v2(-w / 2, -d * .12f), v2(-w * .34f, -d * .22f)}}));
    };
    q.bar0 = bar(.22f, .52f, .075f);
    q.bar1 = bar(.15f, .38f, .050f);
    q.bar2 = bar(.085f, .20f, .026f);
    q.jamb = makeProfile(cat({{v2(-.80, .40), v2(-.80, .30)},
                              arcPts(v2(-.70, .22), .075, 150, 300, 6),
                              {v2(-.62, .22), v2(-.56, .12)},
                              arcPts(v2(-.47, .10), .065, 170, 310, 5),
                              {v2(-.38, .10), v2(-.32, 0), v2(.30, 0), v2(.36, .10), v2(.52, .12), v2(.58, .24),
                               v2(.70, .28), v2(.70, .40)}}));
    q.pier = unionProfile(88, {{v2(0, 0), .80f},
                               {v2(.86f, 0), .265f},
                               {v2(-.86f, 0), .265f},
                               {v2(0, .86f), .265f},
                               {v2(0, -.86f), .265f},
                               {v2(.60f, .60f), .135f},
                               {v2(-.60f, .60f), .135f},
                               {v2(.60f, -.60f), .135f},
                               {v2(-.60f, -.60f), .135f}});
    q.apsePier = unionProfile(
        64, {{v2(0, 0), .56f}, {v2(0, .60f), .21f}, {v2(0, -.60f), .21f}, {v2(.58f, 0), .15f}, {v2(-.58f, 0), .15f}});
    q.apseBundle =
        unionProfile(48, {{v2(0, 0), .30f}, {v2(0, .24f), .20f}, {v2(.29f, .08f), .115f}, {v2(-.29f, .08f), .115f}});
    std::vector<Disc> x = {{v2(0, 0), 1.10f}};
    for (int i = 0; i < 16; i++) {
      float a = i * PI / 8;
      x.push_back({v2(cosf(a), sinf(a)) * (i % 4 == 0   ? 1.16f
                                           : i % 4 == 2 ? 1.10f
                                                        : 1.08f),
                   i % 4 == 0   ? .28f
                   : i % 4 == 2 ? .22f
                                : .14f});
    }
    q.crossPier = unionProfile(144, x);
    q.respond =
        unionProfile(56, {{v2(0, 0), .34f}, {v2(0, .24f), .22f}, {v2(.34f, .06f), .14f}, {v2(-.34f, .06f), .14f}});
    q.bundle = unionProfile(72, {{v2(0, 0), .36f},
                                 {v2(0, .26f), .235f},
                                 {v2(.36f, .10f), .165f},
                                 {v2(-.36f, .10f), .165f},
                                 {v2(.60f, 0), .105f},
                                 {v2(-.60f, 0), .105f}});
    q.rail = makeProfile({v2(-.16f, 0), v2(.16f, 0), v2(.20f, .05f), v2(.20f, .13f), v2(.08f, .20f), v2(-.08f, .20f),
                          v2(-.20f, .13f), v2(-.20f, .05f)});
    q.square = polyProfile(4, 1, PI / 4);
    q.oct = polyProfile(8, 1, PI / 8);
    return q;
  }();
  return P;
}

void cutSpans(float u0, float u1, const std::vector<Opening>& os, float v, Builder::Spans& S) {
  S.push_back(v2(u0, u1));
  for (const Opening& o : os) {
    float hw = 0;
    if (o.round) {
      float d = v - o.vc;
      hw = fabsf(d) < o.r ? sqrtf(o.r * o.r - d * d) : 0;
    } else if (v > o.sill) hw = o.arc.halfWidthAt(v, o.off);
    if (hw <= 0.01f) continue;
    float a = o.u - hw, c = o.u + hw;
    Builder::Spans n;
    for (f2 s : S) {
      if (c <= s.x || a >= s.y) {
        n.push_back(s);
        continue;
      }
      if (a > s.x) n.push_back(v2(s.x, a));
      if (c < s.y) n.push_back(v2(c, s.y));
    }
    S = n;
  }
}

// ---------------------------------------------------------------- carving
void crocket(Builder& b, f3 p, f3 out, f3 up, float s) {
  static const f2 K[7] = {v2(-.04, 0),  v2(.09, .34), v2(.27, .62), v2(.50, .72),
                          v2(.63, .58), v2(.55, .43), v2(.44, .48)};
  static const f2 R[7] = {v2(.10, .05), v2(.17, .07), v2(.15, .06), v2(.17, .08),
                          v2(.18, .11), v2(.13, .09), v2(.04, .04)};
  std::vector<f3> path;
  std::vector<f2> r;
  for (int i = 0; i < 7; i++) {
    path.push_back(p + (out * K[i].x + up * K[i].y) * s);
    r.push_back(R[i] * s);
  }
  b.tube(path, r, 6, simd_cross(up, out));
}
static void onOutline(const Profile& P, float off, float u, f2& p, f2& n) {
  static thread_local std::map<const Profile*, std::vector<float>> cum;
  auto& c = cum[&P];
  int N = P.n();
  if ((int)c.size() != N + 1) {
    c.assign(1, 0);
    for (int i = 0; i < N; i++) c.push_back(c.back() + simd_distance(P.p[i], P.p[(i + 1) % N]));
  }
  float s = (u - floorf(u)) * c.back();
  int i = (int)(std::upper_bound(c.begin(), c.end(), s) - c.begin()) - 1;
  i = std::min(std::max(i, 0), N - 1);
  float t = (s - c[i]) / std::max(1e-6f, c[i + 1] - c[i]);
  p = mix(P.p[i], P.p[(i + 1) % N], t);
  n = norm(mix(P.na[i], P.nb[i], t));
  if (P.radial) {
    float a = atan2f(p.y, p.x);
    p = v2(cosf(a), sinf(a)) * P.radial(a, off);
  } else p += n * off;
}
void leafRing(Builder& b, f3 c, const Profile& P, float off, float y, int count, float size) {
  for (int i = 0; i < count; i++) {
    f2 p, n;
    onOutline(P, off, (i + 0.25f) / count, p, n);
    f3 d = v3(n.x, 0, -n.y);
    crocket(b, v3(c.x + p.x, y, c.z - p.y), d, v3(0, 1, 0), size * b.rnd(.94f, 1.06f));
  }
}
static Ring ringAt(f3 at, float y, float off, float scale = 1) {
  return {{v3(at.x, y, at.z), v3(1, 0, 0), v3(0, 0, -1), v3(0, 1, 0)}, off, scale};
}
void capital(Builder& b, f3 at, const Profile& P, float y0, float h, float leaf, int leaves) {
  b.begin();
  uint8_t km = b.mat;
  if (km == M_STONE) b.mat = M_CARVED;
  std::vector<Ring> R;
  float k = h;
  const float Y[][2] = {{0, -.004f},  {.01f, .03f}, {.045f, .055f}, {.09f, .055f},  {.125f, .03f}, {.14f, .0f},
                        {.40f, .02f}, {.60f, .07f}, {.72f, .13f},   {.725f, .20f},  {.77f, .235f}, {.80f, .235f},
                        {.83f, .20f}, {.85f, .25f}, {.88f, .275f},  {.985f, .275f}, {1, .265f}};
  for (auto& q : Y) R.push_back(ringAt(at, y0 + q[0] * h, q[1] * k));
  b.loft(P, R);
  leafRing(b, at, P, .00f, y0 + .15f * h, leaves, leaf * .80f);
  leafRing(b, at, P, .035f * k, y0 + .38f * h, leaves, leaf);
  b.mat = km;
  b.end();
}
void pierBase(Builder& b, f3 at, const Profile& P, float y0, float h) {
  b.begin();
  std::vector<Ring> R;
  const float Y[][2] = {{0, .34f},     {.30f, .34f},  {.325f, .315f}, {.56f, .315f}, {.585f, .285f}, {.62f, .30f},
                        {.67f, .315f}, {.72f, .30f},  {.745f, .24f},  {.76f, .19f},  {.80f, .155f},  {.835f, .16f},
                        {.85f, .185f}, {.885f, .20f}, {.92f, .18f},   {.94f, .10f},  {.95f, .06f},   {1, 0}};
  for (auto& q : Y) R.push_back(ringAt(at, y0 + q[0] * h, q[1] * std::min(1.0f, h)));
  b.loft(P, R);
  b.end();
}
void drums(Builder& b, f3 at, const Profile& P, float y0, float y1, float h) {
  int n = std::max(1, (int)lroundf((y1 - y0) / h));
  for (int i = 0; i < n; i++)
    b.loftStone(P, {ringAt(at, mix(y0, y1, i / (float)n), 0), ringAt(at, mix(y0, y1, (i + 1) / (float)n), 0)}, .007f);
}
void smallColumn(Builder& b, f3 c, float r, float y1, bool leaves) {
  float y0 = c.y, cap = r * 3.2f, base = r * 1.9f;
  b.lathe(v3(c.x, 0, c.z),
          {v2(r * 1.75f, y0), v2(r * 1.75f, y0 + base * .35f), v2(r * 1.62f, y0 + base * .40f),
           v2(r * 1.70f, y0 + base * .52f), v2(r * 1.55f, y0 + base * .62f), v2(r * 1.22f, y0 + base * .70f),
           v2(r * 1.30f, y0 + base * .85f), v2(r, y0 + base)},
          12);
  b.shaft(v3(c.x, y0 + base, c.z), r, y1 - cap, 1.6f, 12);
  b.begin();
  static const Profile C = circleProfile(12);
  std::vector<Ring> R;
  const float Y[][2] = {{0, 1},       {.03f, 1.18f}, {.10f, 1.18f}, {.13f, 1.0f},  {.5f, 1.12f},
                        {.76f, 1.5f}, {.77f, 1.75f}, {.84f, 1.85f}, {.98f, 1.85f}, {1, 1.8f}};
  for (auto& q : Y) R.push_back(ringAt(c, y1 - cap + q[0] * cap, 0, r * q[1]));
  b.loft(C, R);
  if (leaves)
    for (int i = 0; i < 8; i++) {
      float a = i * PI / 4 + .39f;
      f3 d = v3(cosf(a), 0, sinf(a));
      crocket(b, v3(c.x, y1 - cap * .84f, c.z) + d * r * .98f, d, v3(0, 1, 0), cap * .82f);
    }
  b.end();
}
void pinnacle(Builder& b, f3 c, float w, float bodyH, float spireH) {
  const Profile& Q = prof().square;
  float r = w * .7071f, y = c.y;
  int n = std::max(1, (int)lroundf(bodyH / .55f));
  for (int i = 0; i < n; i++)
    b.loftStone(Q, {ringAt(c, y + bodyH * i / n, 0, r), ringAt(c, y + bodyH * (i + 1) / n, 0, r)}, .01f);
  for (int s = 0; s < 4; s++) {
    // gablets with a blind arch
    float a = s * PI / 2;
    f3 d = v3(cosf(a), 0, sinf(a)), t = v3(-sinf(a), 0, cosf(a)), o = c + d * (w * .5f);
    b.begin();
    float hw = w * .56f, gh = w * 1.15f, y1 = y + bodyH - w * .15f;
    f3 q[8] = {o + t * -hw + v3(0, y1 - y, 0), o + t * hw + v3(0, y1 - y, 0), o + v3(0, y1 - y + gh, 0) - t * .02f,
               o + v3(0, y1 - y + gh, 0) + t * .02f};
    for (int k = 0; k < 4; k++) q[k + 4] = q[k] + d * .13f;
    b.end();
    b.hexa(q, .012f);
    b.begin();
    for (int e = -1; e <= 1; e += 2)
      for (int k = 0; k < 3; k++) {
        f3 g = mix(q[e < 0 ? 4 : 5], (q[6] + q[7]) / 2, (k + .5f) / 3);
        crocket(b, g, norm(t * (float)e + v3(0, .5f, 0)), norm(v3(0, 1, 0) - t * (float)e * .3f), w * .26f);
      }
    b.end();
  }
  float ys = y + bodyH, r1 = r * .80f;
  int m = std::max(2, (int)lroundf(spireH / .7f));
  for (int i = 0; i < m; i++) {
    float a = i / (float)m, e = (i + 1) / (float)m;
    b.begin();
    b.loft(Q, {ringAt(c, ys + spireH * a, 0, mix(r1, .05f, a)), ringAt(c, ys + spireH * e, 0, mix(r1, .05f, e))});
    if (i + 1 < m)
      for (int s = 0; s < 4; s++) {
        float g = PI / 4 + s * PI / 2, k = (a + e) / 2;
        f3 d = v3(cosf(g), 0, -sinf(g));
        crocket(b, v3(c.x, ys + spireH * k, c.z) + d * mix(r1, .05f, k), d, v3(0, 1, 0), w * mix(.30f, .17f, k));
      }
    b.end();
  }
  b.begin();  // finial
  float yf = ys + spireH;
  static const Profile C = circleProfile(8);
  b.loft(C, {ringAt(c, yf - .1f, 0, .05f), ringAt(c, yf + w * .10f, 0, .06f), ringAt(c, yf + w * .14f, 0, w * .13f),
             ringAt(c, yf + w * .20f, 0, w * .13f), ringAt(c, yf + w * .26f, 0, .05f),
             ringAt(c, yf + w * .55f, 0, .035f), ringAt(c, yf + w * .62f, 0, w * .10f),
             ringAt(c, yf + w * .74f, 0, w * .06f), ringAt(c, yf + w * .82f, 0, .01f)});
  for (int s = 0; s < 4; s++) {
    float g = s * PI / 2;
    f3 d = v3(cosf(g), 0, sinf(g));
    crocket(b, v3(c.x, yf + w * .16f, c.z) + d * w * .08f, d, v3(0, 1, 0), w * .36f);
  }
  b.end();
}
void gargoyle(Builder& b, f3 p, f3 o) {
  f3 u = v3(0, 1, 0), s = simd_cross(u, o);
  b.begin();
  b.tube({p, p + o * .5f + u * .02f, p + o * 1.0f + u * .10f, p + o * 1.35f + u * .20f, p + o * 1.55f + u * .24f,
          p + o * 1.75f + u * .20f, p + o * 1.98f + u * .12f},
         {v2(.24, .24), v2(.23, .26), v2(.17, .20), v2(.12, .14), v2(.17, .18), v2(.13, .13), v2(.07, .05)}, 9, s);
  // jaw
  b.tube({p + o * 1.50f + u * .20f, p + o * 1.72f + u * .06f, p + o * 1.90f - u * .02f},
         {v2(.10, .06), v2(.09, .04), v2(.05, .03)}, 6, s);
  for (int e = -1; e <= 1; e += 2) {
    f3 q = s * (float)e;
    b.tube(
        {p + o * 1.50f + u * .36f + q * .09f, p + o * 1.42f + u * .52f + q * .13f, p + o * 1.30f + u * .62f + q * .14f},
        {v2(.05, .04), v2(.05, .025), v2(.012, .01)}, 5, o);
    b.tube({p + o * .85f + u * .22f + q * .12f, p + o * .55f + u * .48f + q * .36f, p + o * .15f + u * .66f + q * .52f},
           {v2(.16, .03), v2(.22, .025), v2(.05, .015)}, 6, o);
    b.tube(
        {p + o * .95f - u * .05f + q * .13f, p + o * 1.15f - u * .26f + q * .17f, p + o * .98f - u * .42f + q * .17f},
        {v2(.07, .07), v2(.055, .055), v2(.05, .04)}, 6, s);
  }
  b.end();
}
void balustrade(Builder& b, f3 a, f3 c, f3 out, float h) {
  f3 up = v3(0, 1, 0), t = norm(c - a);
  float L = simd_distance(a, c);
  b.lineRun(prof().rail, a, c, out, up, 1.3f);
  b.lineRun(prof().rail, a + up * (h - .2f), c + up * (h - .2f), out, up, 1.3f);
  int n = std::max(1, (int)lroundf(L / .82f));
  float w = L / n;
  static const Profile S = circleProfile(8);
  for (int i = 0; i < n; i++) {
    f3 m = a + t * (w * (i + .5f));
    b.begin();
    for (int e = -1; e <= 1; e += 2)
      b.tube({m + t * (e * w * .5f) + up * .18f, m + t * (e * w * .5f) + up * (h - .18f)},
             {v2(.065, .085), v2(.065, .085)}, 6, t, false);
    float r = std::min(w * .5f, (h - .38f) * .5f) - .01f;
    std::vector<f3> P;
    std::vector<f2> R;
    for (int k = 0; k <= 24; k++) {
      // four-lobed openwork
      float g = k * 2 * PI / 24, rr = r * (.80f + .20f * fabsf(cosf(2 * g)));
      P.push_back(m + up * (h * .5f - .01f) + (t * cosf(g) + up * sinf(g)) * rr);
      R.push_back(v2(.05, .07));
    }
    b.tube(P, R, 5, out, false);
    b.end();
  }
}

// ---------------------------------------------------------------- openwork
void circleBar(Builder& b, const Profile& P, f2 c, float r, float z, float stone) {
  b.ribArc(
      P,
      [&](float t) {
        float a = t * 2 * PI;
        Frame f;
        f.o = v3(c.x + cosf(a) * r, c.y + sinf(a) * r, z);
        f.t = v3(-sinf(a), cosf(a), 0);
        f.a = v3(cosf(a), sinf(a), 0);
        f.b = v3(0, 0, 1);
        return f;
      },
      2 * PI * r, stone, std::max(2, (int)ceilf(stone / std::max(.10f, r * .22f))), .005f);
}
void lineBar(Builder& b, const Profile& P, f2 p, f2 q, float z, float stone) {
  f2 d = norm(q - p);
  b.lineRun(P, v3(p.x, p.y, z), v3(q.x, q.y, z), v3(d.y, -d.x, 0), v3(0, 0, 1), stone, .005f);
}
void arcBar(Builder& b, const Profile& P, f2 c, float r, float a0, float a1, float z, float stone) {
  float len = fabsf(a1 - a0) * r;
  b.ribArc(
      P,
      [&](float t) {
        float a = mix(a0, a1, t), s = a1 > a0 ? 1 : -1;
        Frame f;
        f.o = v3(c.x + cosf(a) * r, c.y + sinf(a) * r, z);
        f.t = v3(-sinf(a), cosf(a), 0) * s;
        f.a = v3(cosf(a), sinf(a), 0);
        f.b = v3(0, 0, 1);
        return f;
      },
      len, stone, std::max(3, (int)ceilf(std::min(stone, len) / std::max(.05f, r * .25f))), .004f);
}
// The outer edge of overlapping circles, kept inside a limit: gives trefoils, quatrefoils and cusped heads.
void unionArcs(Builder& b, const Profile& P, const std::vector<Disc>& C, const std::function<bool(f2)>& keep, float z) {
  const int N = 180;
  for (size_t i = 0; i < C.size(); i++) {
    auto ok = [&](int k) {
      float a = k * 2 * PI / N;
      f2 p = C[i].c + v2(cosf(a), sinf(a)) * C[i].r;
      for (size_t j = 0; j < C.size(); j++)
        if (j != i && simd_distance(p, C[j].c) < C[j].r - 1e-4f) return false;
      return keep(p);
    };
    int s = -1;
    for (int k = 0; k < N; k++)
      if (ok(k) && !ok(k + N - 1)) {
        s = k;
        break;
      }
    if (s < 0) {
      if (ok(0)) circleBar(b, P, C[i].c, C[i].r, z, .8f);
      continue;
    }
    for (int k = s, e; k < s + N; k = e) {
      while (k < s + N && !ok(k)) k++;
      if (k >= s + N) break;
      e = k;
      while (e < s + N && ok(e)) e++;
      if (e - k > 2) arcBar(b, P, C[i].c, C[i].r, (k - .5f) * 2 * PI / N, (e - .5f) * 2 * PI / N, z, .7f);
    }
  }
}
void foils(Builder& b, const Profile& P, f2 c, float r, int n, float ph, float z) {
  float sn = sinf(PI / n), rf = r * sn / (1 + sn) * 1.12f, df = r - rf;
  std::vector<Disc> C;
  for (int i = 0; i < n; i++) {
    float a = ph + i * 2 * PI / n;
    C.push_back({c + v2(cosf(a), sinf(a)) * df, rf});
  }
  unionArcs(b, P, C, [](f2) { return true; }, z);
}
void cuspedHead(Builder& b, const Profile& P, float u, const Arc2& A, float z) {
  float s = A.s, y = A.y0 - s * .1f;
  std::vector<Disc> C = {
      {v2(u - s * .44f, y), s * .56f}, {v2(u + s * .44f, y), s * .56f}, {v2(u, y + A.h * .52f), s * .50f}};
  unionArcs(
      b, P, C,
      [&](f2 p) {
        return p.y > y - s * .1f && fabsf(p.x - u) < A.halfWidthAt(p.y) - .01f &&
               (fabsf(p.x - u) > s * .5f || p.y > y + s * .3f);
      },
      z);
}
void tracery(Builder& b, float u, const Arc2& A, float sill, float z, int depth, int level) {
  const Profile& B = level == 0 ? prof().bar0 : prof().bar1;
  float bw = level == 0 ? .22f : .15f;
  if (depth == 0) {
    cuspedHead(b, prof().bar2, u, A, z);
    return;
  }
  float s = (A.s - bw / 2) / 2, uc = (A.s + bw / 2) / 2, drop = A.h * (level == 0 ? .06f : .10f);
  Arc2 S(s, A.y0 - drop, s * A.h / A.s);
  lineBar(b, B, v2(u, sill), v2(u, S.y0), z, 1.5f);
  for (int e = -1; e <= 1; e += 2) {
    b.archRing(B, S, v3(u + e * uc, 0, z), v3(1, 0, 0), v3(0, 1, 0), .7f, bw / 2, 0);
    tracery(b, u + e * uc, S, sill, z, depth - 1, level + 1);
  }
  float lo = S.y0, hi = A.y0 + A.h;
  auto rad = [&](float v) { return A.R - sqrtf(A.cx * A.cx + (v - A.y0) * (v - A.y0)); };
  for (int i = 0; i < 40; i++) {
    float v = (lo + hi) / 2, d2 = sqrtf((uc + S.cx) * (uc + S.cx) + (v - S.y0) * (v - S.y0)) - S.R - bw / 2;
    if (rad(v) > d2) lo = v;
    else hi = v;
  }
  float r = rad(lo);
  circleBar(b, B, v2(u, lo), r, z, .7f);
  foils(b, prof().bar2, v2(u, lo), r - bw / 2, level == 0 ? 8 : 4, level == 0 ? PI / 8 : 0, z);
}
std::vector<f2> archOutline(float u, const Arc2& A, float sill, int n) {
  std::vector<f2> o = {v2(u - A.s, sill), v2(u + A.s, sill)};
  for (int i = 0; i <= n; i++) {
    f2 p = A.at(i / (float)n);
    o.push_back(v2(u + p.x, p.y));
  }
  for (int i = n - 1; i >= 0; i--) {
    f2 p = A.at(i / (float)n);
    o.push_back(v2(u - p.x, p.y));
  }
  return o;
}
void openingFrame(Builder& b, const Profile& P, float u, const Arc2& A, float sill, float z, float stone) {
  for (int e = -1; e <= 1; e += 2)
    b.lineRun(P, v3(u + e * A.s, sill, z), v3(u + e * A.s, A.y0, z), v3(0, 0, 1), v3((float)e, 0, 0), stone);
  b.archRing(P, A, v3(u, 0, z), v3(1, 0, 0), v3(0, 1, 0), stone);
}
void pane(Builder& b, float u, const Arc2& A, float sill, float z, int tex, float open) {
  std::vector<f2> o = archOutline(u, A, sill);
  float x0 = u - A.s;
  for (f2& p : o) p -= v2(x0, sill);
  b.glass(o, v3(x0, sill, z), v3(1, 0, 0), v3(0, 1, 0), v3(0, 0, -1), v2(2 * A.s, A.y0 + A.h - sill), tex, open);
}

void roundPane(Builder& b, f2 c, float r, float z, int tex, float open) {
  std::vector<f2> o;
  for (int i = 0; i < 48; i++) {
    float a = i * 2 * PI / 48;
    o.push_back(v2(r + cosf(a) * r, r + sinf(a) * r));
  }
  b.glass(o, v3(c.x - r, c.y - r, z), v3(1, 0, 0), v3(0, 1, 0), v3(0, 0, -1), v2(2 * r, 2 * r), tex, open);
}
// A steep gable: coursed fill, moulded rake, leaves along the rake and a finial
void gable(Builder& b, f3 l, f3 r, float rise, float w0, float w1, float leaf, const Arc2* cut, float cutOff,
           float cutU) {
  float x0 = l.x, x1 = r.x, y = l.y, m = (x0 + x1) / 2, hw = (x1 - x0) / 2;
  const Arc2 own(hw * .70f, y - .02f, hw * .92f);
  bool canopy = !cut && hw < 1.05f;
  if (canopy) {
    cut = &own;
    cutOff = 0;
    cutU = m;
  }
  b.ashlar(
      y, y + rise, w0, w1,
      [&](float v, Builder::Spans& s) {
        float k = hw * (1 - (v - y) / rise);
        if (k <= .04f) return;
        float h = cut ? cut->halfWidthAt(v, cutOff) : 0;
        if (h <= .01f) s.push_back(v2(m - k, m + k));
        else {
          if (cutU - h > m - k + .01f) s.push_back(v2(m - k, cutU - h));
          if (cutU + h < m + k - .01f) s.push_back(v2(cutU + h, m + k));
        }
      },
      canopy ? .30f : .42f, .8f, 1);
  if (canopy && hw > .3f) cuspedHead(b, prof().bar2, m, own, w1 - .07f);
  static const Profile rake =
      mirrored(cat({{v2(0, 0), v2(.16, 0)}, arcPts(v2(.20, .07), .07, -100, 60, 4), {v2(.17, .20), v2(0, .22)}}));
  float zc = (w0 + w1) / 2, thin = clampf(hw / 1.5f, .24f, 1.f);  // the moulding follows the size of the gable
  Profile R = rake;
  for (f2& q : R.p) {
    q.x *= (w1 - w0) / .36f;
    q.y *= thin;
  }
  for (int e = -1; e <= 1; e += 2) {
    f3 a = v3(m + e * hw, y, zc), c = v3(m, y + rise, zc), t = norm(c - a), n = norm(v3((float)e * rise, hw, 0));
    b.lineRun(R, a, c, v3(0, 0, 1), n, .9f);
    if (leaf > 0) {
      b.begin();
      int k = std::max(2, (int)(simd_distance(a, c) / (leaf * 1.35f)));
      for (int i = 1; i < k; i++)
        crocket(b, mix(a, c, i / (float)k) + n * .18f * thin + v3(0, 0, (w1 - w0) * .30f), n, t, leaf);
      b.end();
    }
  }
  if (leaf > 0) {
    b.begin();
    f3 c = v3(m, y + rise + .1f * thin, zc);
    b.tube({c, c + v3(0, leaf * 1.6f, 0)}, {v2(leaf * .16f, leaf * .16f), v2(leaf * .10f, leaf * .10f)}, 6,
           v3(1, 0, 0));
    for (int k = 0; k < 2; k++)
      for (int i = 0; i < 4; i++) {
        float a = i * PI / 2;
        f3 d = v3(cosf(a), 0, sinf(a));
        crocket(b, c + v3(0, leaf * (.5f + k * .8f), 0), d, v3(0, 1, 0), leaf * (1.1f - .45f * k));
      }
    b.end();
  }
}

// ---------------------------------------------------------------- vaults
void ribVault(Builder& b, const VaultSpec& v, float zone, Stage ribs, Stage webs) {
  const int N = (int)v.c.size();
  f3 up = v3(0, 1, 0), C = v3(0, 0, 0);
  for (f3 q : v.c) C += q / (float)N;
  if (v.ownCentre) C = v.centre;
  C.y = 0;
  auto flat = [](f3 p) {
    p.y = 0;
    return p;
  };
  std::vector<Arc2> E, D;
  for (int i = 0; i < N; i++) {
    float hs = simd_distance(flat(v.c[i]), flat(v.c[(i + 1) % N])) / 2;
    E.push_back(Arc2(hs, v.y0 + v.e[i].stilt, std::max(hs * .5f, v.e[i].crown - v.y0 - v.e[i].stilt)));
    D.push_back(Arc2(simd_distance(flat(v.c[i]), C), v.y0, v.boss - v.y0));
  }
  auto edge = [&](int i, int end, float t, float off) {
    f3 a = flat(v.c[i]), c = flat(v.c[(i + 1) % N]), m = (a + c) / 2, d = norm(end ? c - a : a - c);
    float st = v.e[i].stilt, tot = st + E[i].len(), s = t * tot;
    if (s < st) return m + d * (E[i].s + off) + up * (v.y0 + s);
    f2 q = E[i].at((s - st) / E[i].len(), off);
    return m + d * q.x + up * q.y;
  };
  auto diag = [&](int i, float t, float off) {
    f2 q = D[i].at(t, off);
    return C + norm(flat(v.c[i]) - C) * q.x + up * q.y;
  };
  auto frame = [&](const std::function<f3(float, float)>& g, float t, float apex) {
    if (apex > 0 && t > .9995f) {
      Frame f;
      f.o = g(1, 0);
      f3 h = f.o - g(.99f, 0);
      h.y = 0;
      f.t = norm(h);
      f.b = up * apex;
      f.a = norm(simd_cross(f.t, up));
      return f;
    }
    float e = .004f, a = std::max(0.0f, t - e), c = std::min(1.0f, t + e);
    Frame f;
    f.o = g(t, 0);
    f.t = norm(g(c, 0) - g(a, 0));
    f3 o = norm(g(t, .2f) - g(t, 0));
    f.b = o;
    f.a = norm(simd_cross(f.t, o));
    return f;
  };
  float yt = v.boss;
  b.kind = K_RIB;
  when(b, ribs, zone, v.y0, yt);
  for (int i = 0; i < N; i++) {
    if (v.e[i].rib)
      for (int e = 0; e < 2; e++)
        b.ribArc(
            *v.e[i].rib,
            [&](float t) { return frame([&](float s, float o) { return edge(i, e, s, o); }, t, E[i].apex(0)); },
            v.e[i].stilt + E[i].len(), .62f, 2);
    if (v.noDiag.empty() || !v.noDiag[i])
      b.ribArc(
          *v.diag, [&](float t) { return frame([&](float s, float o) { return diag(i, s, o); }, t * .985f, 0); },
          D[i].len(), .62f, 2);
  }
  if (v.bossR > 0) {
    b.begin();
    uint8_t km = b.mat;
    b.mat = M_CARVED;
    float r = v.bossR, y = v.boss;
    static const Profile Q = circleProfile(20);
    auto rg = [&](float dy, float s) { return Ring{{C + up * (y + dy), v3(1, 0, 0), v3(0, 0, -1), up}, 0, s}; };
    b.loft(Q, {rg(-.20f, r * .30f), rg(-.17f, r * .42f), rg(-.12f, r * .46f), rg(-.10f, r * .78f), rg(-.05f, r * .95f),
               rg(.02f, r), rg(.12f, r), rg(.45f, r * .9f)});
    for (int i = 0; i < 12; i++) {
      float a = i * PI / 6;
      f3 d = v3(cosf(a), 0, sinf(a));
      crocket(b, C + up * (y - .06f) + d * r * .30f, d, -up, r * .62f);
    }
    b.mat = km;
    b.end();
  }
  b.kind = K_WEB;
  uint8_t km = b.mat;
  b.mat = M_WEB;
  when(b, webs, zone, v.y0, yt);
  for (int i = 0; i < N; i++) {
    if (!v.e[i].skin) continue;
    for (int e = 0; e < 2; e++) {
      int k = e ? (i + 1) % N : i;
      float od = v.diagDepth - .10f, oe = v.e[i].depth - .10f, len = std::max(D[k].len(), v.e[i].stilt + E[i].len());
      b.web([&](float t) { return diag(k, t, od); }, [&](float t) { return edge(i, e, t, oe); },
            v3(C.x, v.y0 - .5f, C.z), len, v.course, v.block, v.thick, .55f);
    }
  }
  b.mat = km;
}

// ---------------------------------------------------------------- one bay of the main wall
void stringCourse(Builder& b, const Profile& P, float x0, float x1, float y, float z, float dir) {
  b.lineRun(P, v3(x0, y, z), v3(x1, y, z), v3(0, 0, dir), v3(0, 1, 0), 1.25f);
}
static const Arc2& arcadeArc(float L) {
  static thread_local std::map<int, Arc2> m;
  int k = (int)(L * 1000);
  auto i = m.find(k);
  if (i == m.end()) {
    float s = L / 2 - .96f;
    i = m.emplace(k, Arc2(s, yCap, s * 1.80f)).first;
  }
  return i->second;
}

void wallShafts(Builder& b, float zone, float y0, const Profile& S) {
  b.mat = M_STONE;
  b.kind = K_PIER;
  f3 at = v3(0, 0, WI);
  when(b, S_ARC, zone, y0, yTri);
  drums(b, at, S, y0, yTri - .02f, 1.35f);
  when(b, S_TRI, zone, yTri, yTri1);
  b.loftStone(S,
              {ringAt(at, yTri - .02f, .0f), ringAt(at, yTri + .05f, .05f), ringAt(at, yTri + .20f, .06f),
               ringAt(at, yTri + .28f, .0f)},
              0);
  drums(b, at, S, yTri + .28f, yTri1, 1.6f);
  when(b, S_CLR, zone, yTri1, yTop);
  b.loftStone(S,
              {ringAt(at, yTri1, .0f), ringAt(at, yTri1 + .07f, .05f), ringAt(at, yTri1 + .22f, .06f),
               ringAt(at, yTri1 + .30f, .0f)},
              0);
  drums(b, at, S, yTri1 + .30f, ySpr - .95f, 1.6f);
  capital(b, at, S, ySpr - .95f, .95f, .40f, 16);
  drums(b, v3(0, 0, WI + .10f), S, ySpr, ySpr + 4.4f, .7f);  // the solid block that the ribs grow out of
}

void mainPier(Builder& b, float z, const Profile& P, const Profile& S) {
  b.mat = M_STONE;
  b.kind = K_PIER;
  f3 at = v3(0, 0, NW);
  when(b, S_BASE, z, 0, 1);
  pierBase(b, at, P, 0, 1.15f);
  when(b, S_LOW, z, 0, yCap);
  drums(b, at, P, 1.15f, yCap - 1.05f, .62f);
  capital(b, at, P, yCap - 1.05f, 1.05f, .46f, 28);
  wallShafts(b, z, yCap, S);
}

void sideBay(Builder& b, const BayOpt& o) {
  const Profiles& P = prof();
  float L = o.L, m = L / 2, z = o.zone;
  b.mat = M_STONE;
  if (o.pier) mainPier(b, z, P.pier, P.bundle);
  // Arcade: two rings of voussoirs, then the wall that rides on them
  Arc2 A = o.narrow ? Arc2(L / 2 - .74f, yCap + 3.1f, (L / 2 - .74f) * 1.9f) : arcadeArc(L);
  if (!o.groundWindow) {
    b.kind = K_ARCH;
    when(b, S_ARC, z, yCap, yTri);
    b.archRing(P.arcIn, A, v3(m, 0, NW), v3(1, 0, 0), v3(0, 1, 0), .46f, 0);
    if (!o.narrow) b.archRing(P.arcOut, A, v3(m, 0, NW), v3(1, 0, 0), v3(0, 1, 0), .46f, .42f);
    else
      for (int e = -1; e <= 1; e += 2)
        b.lineRun(P.arcIn, v3(m + e * A.s, yCap, NW), v3(m + e * A.s, A.y0, NW), v3(0, 0, 1), v3((float)e, 0, 0), .5f);
    b.kind = K_WALL;
    when(b, S_ARC, z, yCap - 6, yTri);
    std::vector<Opening> op = {{m, A, 0, o.narrow ? .44f : .88f}};
    b.ashlar(yCap, yTri, WI, WO, [&](float v, Builder::Spans& s) { cutSpans(0, L, op, v, s); }, .43f, .80f, 2);
  } else {
    b.kind = K_WALL;
    Arc2 W(2.05f, 9.6f, 3.7f);
    std::vector<Opening> op = {{m, W, 4.6f, .40f}};
    when(b, S_LOW, z, 0, yTri);
    b.ashlar(
        0, yTri, WI, WO, [&](float v, Builder::Spans& s) { cutSpans(0, L, op, v, s); }, .43f, .85f, 2, M_STONE,
        M_STONE_OUT);
    openingFrame(b, P.jamb, m, W, 4.6f, NW + .05f, .62f);
    b.kind = K_TRACERY;
    tracery(b, m, W, 4.6f, NW + .05f, 1, 0);
    when(b, S_GLASS, z, 0, 20);
    pane(b, m, W, 4.6f, NW + .05f, G_AISLE + o.tex % 6, .8f);
  }
  // Triforium: a dark passage behind small columns
  when(b, S_TRI, z, yTri, yTri1);
  b.kind = K_WALL;
  float sm = o.narrow ? .40f : .58f;
  stringCourse(b, P.string, sm, L - sm, yTri - .05f, WI, -1);
  int na = std::max(2, (int)lroundf((L - 1.3f) / 1.52f));
  float x0 = o.narrow ? .50f : .66f, pitch = (L - 2 * x0) / na, half = pitch / 2 - .10f, ys = 19.0f;
  Arc2 T(half, ys, half * 1.45f);
  std::vector<Opening> to;
  for (int i = 0; i < na; i++) to.push_back({x0 + pitch * (i + .5f), T, 0, .15f});
  b.box(v3(.02f, yTri - .02f, WI + .02f), v3(L / 2, yTri + .30f, WO), .01f);
  b.box(v3(L / 2, yTri - .02f, WI + .02f), v3(L - .02f, yTri + .30f, WO), .01f);
  b.kind = K_ORNAMENT;
  for (int i = 0; i <= na; i++) { smallColumn(b, v3(x0 + pitch * i, yTri + .30f, WI + .20f), .085f, ys); }
  static const Profile triRing = mirrored(cat({{v2(0, .0), v2(.07, .0), v2(.09, .04)},
                                               arcPts(v2(.135, .035), .035, -120, 60, 4),
                                               {v2(.17, .09), v2(.17, .17), v2(0, .17)}}));
  for (int i = 0; i < na; i++) {
    float u = x0 + pitch * (i + .5f);
    b.archRing(triRing, T, v3(u, 0, WI + .20f), v3(1, 0, 0), v3(0, 1, 0), .5f);
    cuspedHead(b, P.bar2, u, T, WI + .20f);
  }
  b.kind = K_WALL;
  b.ashlar(
      ys, yTri1, WI + .05f, WI + .36f, [&](float v, Builder::Spans& s) { cutSpans(.0f, L, to, v, s); }, .40f, .75f, 1);
  b.ashlar(
      yTri + .30f, yTri1, WO - .42f, WO, [&](float v, Builder::Spans& s) { s.push_back(v2(0, L)); }, .46f, .95f, 1);
  b.box(v3(.02f, yTri1 - .02f, WI + .04f), v3(L / 2, yTri1 + .30f, WO), .01f);
  b.box(v3(L / 2, yTri1 - .02f, WI + .04f), v3(L - .02f, yTri1 + .30f, WO), .01f);
  stringCourse(b, P.string, sm, L - sm, yTri1 - .02f, WI, -1);
  b.begin();  // leaf band under the triforium
  {
    uint8_t k = b.mat;
    b.mat = M_CARVED;
    int nl = (int)(L / .33f);
    for (int i = 1; i < nl; i++) crocket(b, v3(i * L / nl, yTri - .10f, WI - .01f), v3(0, 0, -1), v3(0, -1, 0), .27f);
    b.mat = k;
  }
  b.end();
  // Clerestory
  when(b, S_CLR, z, yTri1, yTop);
  float hw = m - (o.narrow ? .66f : .92f);
  Arc2 W(hw, 31.7f, o.narrow ? 2.6f : 5.05f);
  if (o.narrow) W = Arc2(hw, 33.6f, 2.7f);
  std::vector<Opening> op = {{m, W, yClr, .38f}};
  b.lineRun(P.sill, v3(m - hw - .3f, yTri1 + .28f, WI), v3(m + hw + .3f, yTri1 + .28f, WI), v3(0, 0, -1), v3(0, 1, 0),
            1.2f);
  b.ashlar(
      yTri1 + .30f, yTop, WI, WO, [&](float v, Builder::Spans& s) { cutSpans(0, L, op, v, s); }, .44f, .82f, 2, M_STONE,
      M_STONE_OUT);
  float zg = NW + .05f;
  b.kind = K_TRACERY;
  openingFrame(b, P.jamb, m, W, yClr, zg, .62f);
  tracery(b, m, W, yClr, zg, L > 5 ? 2 : 1);
  when(b, S_GLASS, z, 10, 40);
  pane(b, m, W, yClr, zg, o.narrow ? G_APSE + o.tex % 7 : G_CLERE + o.tex % 8, .8f);
  // Wall head: cornice, gutter, openwork parapet
  when(b, S_TOP, z, yTop, yTop + 2);
  b.kind = K_WALL;
  b.mat = M_STONE_OUT;
  stringCourse(b, P.cornice, 0, L, yTop - .05f, WO, 1);
  b.box(v3(0, yTop, WI + .1f), v3(L, yTop + .6f, WO), .01f);
  b.kind = K_ORNAMENT;
  if (!o.narrow) {  // a gable over the window rises through the parapet
    float gx = W.s + .55f;
    when(b, S_TOP, z, W.y0 + 2, yTop + 6);
    gable(b, v3(m - gx, W.y0 + .7f, 0), v3(m + gx, W.y0 + .7f, 0), 12.4f, WO + .02f, WO + .30f, .42f, &W, .40f, m);
    balustrade(b, v3(.45f, yTop + .62f, WO + .22f), v3(m - 1.7f, yTop + .62f, WO + .22f), v3(0, 0, 1), 1.15f);
    balustrade(b, v3(m + 1.7f, yTop + .62f, WO + .22f), v3(L - .45f, yTop + .62f, WO + .22f), v3(0, 0, 1), 1.15f);
  } else balustrade(b, v3(0, yTop + .62f, WO + .22f), v3(L, yTop + .62f, WO + .22f), v3(0, 0, 1), 1.15f);
  b.mat = M_STONE;
}

void aisleBay(Builder& b, const BayOpt& o) {
  const Profiles& P = prof();
  float L = o.L, m = L / 2, z = o.zone;
  // Respond on the outer wall
  b.kind = K_PIER;
  b.mat = M_STONE;
  f3 r = v3(0, 0, AI);
  when(b, S_BASE, z, 0, 1);
  pierBase(b, r, P.respond, 0, 1.0f);
  when(b, S_LOW, z, 0, yCap);
  drums(b, r, P.respond, 1.0f, yCap - .75f, 1.1f);
  capital(b, r, P.respond, yCap - .75f, .75f, .34f, 12);
  // Wall and window
  Arc2 W(2.15f, 9.5f, 3.75f);
  std::vector<Opening> op = {{m, W, 4.6f, .40f}};
  b.kind = K_WALL;
  when(b, S_LOW, z, 0, yAisle);
  b.ashlar(
      0, 4.55f, AI, AO, [&](float, Builder::Spans& s) { s.push_back(v2(0, L)); }, .45f, .92f, 2, M_STONE, M_STONE_OUT);
  b.ashlar(
      4.55f, yAisle, AI, AO, [&](float v, Builder::Spans& s) { cutSpans(0, L, op, v, s); }, .44f, .85f, 2, M_STONE,
      M_STONE_OUT);
  b.lineRun(P.sill, v3(m - 2.4f, 4.28f, AI), v3(m + 2.4f, 4.28f, AI), v3(0, 0, -1), v3(0, 1, 0), 1.2f);
  stringCourse(b, P.string, .5f, L - .5f, 3.95f, AI, -1);
  // Blind arcade and a stone bench along the wall
  int na = (int)lroundf((L - 1.1f) / 1.05f);
  float pitch = (L - 1.1f) / na;
  Arc2 T(pitch / 2 - .07f, 2.75f, pitch * .52f);
  static const Profile dado = mirrored(cat(
      {{v2(0, .0), v2(.04, .0)}, arcPts(v2(.08, .03), .03, -100, 60, 4), {v2(.12, .07), v2(.12, .13), v2(0, .13)}}));
  b.kind = K_ORNAMENT;
  for (int i = 0; i <= na; i++) smallColumn(b, v3(.55f + pitch * i, .52f, AI - .16f), .06f, 2.75f);
  for (int i = 0; i < na; i++) {
    b.archRing(dado, T, v3(.55f + pitch * (i + .5f), 0, AI - .13f), v3(1, 0, 0), v3(0, 1, 0), .5f);
  }
  for (int i = 0; i < 4; i++)
    b.box(v3(mix(.42f, L - .42f, i / 4.0f), 0, AI - .46f), v3(mix(.42f, L - .42f, (i + 1) / 4.0f), .50f, AI + .02f),
          .02f);
  float zg = NW + AW - .02f;
  b.kind = K_TRACERY;
  {
    Profile J = P.jamb;
    for (f2& q : J.p) q.x *= .78f;
    openingFrame(b, J, m, W, 4.6f, zg, .62f);
  }
  tracery(b, m, W, 4.6f, zg, 1);
  when(b, S_GLASS, z, -10, 20);
  pane(b, m, W, 4.6f, zg, 8 + o.tex % 6, .75f);
  // Vault
  VaultSpec v;
  float zi = WO + .01f, ze = AI - .30f;
  v.c[0] = v3(0, 0, zi);
  v.c[1] = v3(L, 0, zi);
  v.c[2] = v3(L, 0, ze);
  v.c[3] = v3(0, 0, ze);
  v.y0 = yCap;
  v.boss = 14.75f;
  v.diag = &P.aisleDiag;
  v.diagDepth = .42f;
  v.thick = .20f;
  v.bossR = .32f;
  v.e[0] = {.4f, 14.35f, nullptr, .10f};
  v.e[2] = {.4f, 14.35f, &P.wallRib, .36f};
  v.e[1] = {0, 14.2f, nullptr, .48f};
  v.e[3] = {0, 14.2f, &P.aisleRib, .48f};
  b.mat = M_STONE;
  ribVault(b, v, z, S_AVAULT, S_AVAULT);
  // Head of the wall and the lean-to roof
  b.kind = K_WALL;
  b.mat = M_STONE_OUT;
  when(b, S_TRI, z, yAisle - 1, yTri1);
  stringCourse(b, P.cornice, 0, L, yAisle - .05f, AO, 1);
  b.box(v3(0, yAisle, AI + .1f), v3(L, yAisle + .5f, AO), .01f);
  b.kind = K_ORNAMENT;
  balustrade(b, v3(.9f, yAisle + .55f, AO + .22f), v3(L - .9f, yAisle + .55f, AO + .22f), v3(0, 0, 1), 1.05f);
  b.kind = K_ROOF;
  int nc = std::max(1, (int)lroundf(L / .92f)), nr = 4;
  f3 e0 = v3(0, yAisle + .45f, AO - .15f), e1 = v3(0, yTri1 - .15f, WO + .02f);
  for (int i = 0; i < nc; i++)
    for (int j = 0; j < nr; j++) {
      f3 a = mix(e0, e1, j / (float)nr), c = mix(e0, e1, (j + 1) / (float)nr),
         n = norm(v3(0, e0.z - e1.z, e1.y - e0.y));
      f3 q[8];
      float xa = i * L / nc, xb = (i + 1) * L / nc;
      for (int k = 0; k < 8; k++)
        q[k] = (k & 2 ? c : a) + v3(k & 1 ? xb : xa, 0, 0) + n * (k & 4 ? .05f + .012f * (nr - j) : -.02f);
      b.mat = M_LEAD;
      b.hexa(q, .004f);
    }
  b.mat = M_LEAD;
  b.begin();
  for (int i = 0; i <= nc; i++)
    b.tube({v3(i * L / nc, e0.y + .08f, e0.z), v3(i * L / nc, e1.y + .06f, e1.z)}, {v2(.035, .035), v2(.035, .035)}, 6,
           v3(1, 0, 0), false);
  b.end();
  b.mat = M_STONE;
}

// ---------------------------------------------------------------- buttress pier and its two flyers, on a bay line
void buttress(Builder& b, float zone, bool withFlyers, float hw) {
  b.mat = M_STONE_OUT;
  b.kind = K_BUTTRESS;
  const float zi = AO - .02f;
  struct Step {
    float y0, y1, z0, z1;
  };
  const Step S[] = {{0, 1.4f, zi, 20.0f},
                    {1.4f, 9.2f, zi, 19.6f},
                    {9.2f, 16.6f, zi, 19.0f},
                    {16.6f, 25.4f, 14.55f, 18.4f},
                    {25.4f, 33.6f, 14.55f, 17.7f}};
  when(b, S_BUT, zone, 0, 34);
  b.push(Xf::move(-hw, 0, 0));
  for (int i = 0; i < 5; i++) {
    const Step& s = S[i];
    float w = i == 0 ? hw + .12f : hw;
    // Laid as courses along the depth of the pier, two stones thick
    Xf q;
    q.x = v3(0, 0, 1);
    q.z = v3(1, 0, 0);
    q.o = v3(hw - w, 0, 0);
    b.push(q);
    b.ashlar(
        s.y0, s.y1, 0, 2 * w, [&](float, Builder::Spans& sp) { sp.push_back(v2(s.z0, s.z1)); }, .46f, .95f, 2,
        M_STONE_OUT, M_STONE_OUT);
    b.pop();
    if (i < 4 && i > 0) {  // sloped weathering at each step back
      float z1 = S[i + 1].z1, h = (s.z1 - z1) * 1.25f;
      f3 c[8] = {v3(-.06f, s.y1, z1 - .02f),           v3(2 * hw + .06f, s.y1, z1 - .02f),
                 v3(-.06f, s.y1 + h + .1f, z1 - .02f), v3(2 * hw + .06f, s.y1 + h + .1f, z1 - .02f),
                 v3(-.06f, s.y1, s.z1 + .12f),         v3(2 * hw + .06f, s.y1, s.z1 + .12f),
                 v3(-.06f, s.y1 + .14f, s.z1 + .12f),  v3(2 * hw + .06f, s.y1 + .14f, s.z1 + .12f)};
      b.hexa(c, .02f);
    }
  }
  b.pop();
  b.kind = K_ORNAMENT;
  when(b, S_FLY, zone, 33, 48);
  pinnacle(b, v3(0, 33.6f, 16.1f), 1.75f, 2.2f, 6.4f);
  pinnacle(b, v3(0, 25.4f, 18.06f), .70f, 1.3f, 2.8f);
  gargoyle(b, v3(0, yAisle + .1f, 18.9f), v3(0, 0, 1));
  // A saint under a canopy on the face of each pier, and moulded bands
  when(b, S_BUT, zone, 0, 34);
  for (int e = -1; e <= 1; e += 2) smallColumn(b, v3(e * hw * .72f, 25.55f, 17.9f), .085f, 29.2f);
  gable(b, v3(-hw * .98f, 29.2f, 0), v3(hw * .98f, 29.2f, 0), 2.7f, 17.62f, 18.10f, .24f);
  placeStatue(b, v3(0, 25.6f, 18.02f), v3(0, 0, 1), 2.5f, (int)(b.rnd() * STATUES), false);
  for (float y : {9.0f, 16.4f, 25.2f}) {
    float z1 = y < 10 ? 19.6f : y < 17 ? 19.0f : 18.4f;
    b.lineRun(prof().string, v3(-hw, y - .3f, z1), v3(hw, y - .3f, z1), v3(0, 0, 1), v3(0, 1, 0), 1);
    for (int e = -1; e <= 1; e += 2)
      b.lineRun(prof().string, v3(e * hw, y - .3f, zi), v3(e * hw, y - .3f, z1 + .2f), v3((float)e, 0, 0), v3(0, 1, 0),
                1);
  }
  if (withFlyers) flyers(b, zone, std::min(.31f, hw * .42f));
  b.mat = M_STONE;
}
void flyers(Builder& b, float zone, float fw) {
  const Profiles& P = prof();
  b.mat = M_STONE_OUT;
  // Flyers: quarter arches; the thrust of the vault runs down them
  b.kind = K_FLYER;
  static const Profile fly =
      mirrored({v2(0, 0), v2(.20f, 0), v2(.25f, .05f), v2(.36f, .12f), v2(.36f, .62f), v2(0, .62f)});
  float zw = WO + .42f, span = 14.55f - zw;
  const float YC[2] = {22.6f, 28.9f}, TOPW[2] = {31.2f, 37.6f}, TOPB[2] = {26.2f, 32.7f};
  for (int f = 0; f < 2; f++) {
    float R = span, yc = YC[f];
    when(b, S_FLY, zone, yc, yc + 9);
    b.ribArc(
        fly,
        [&](float t) {
          float a = t * PI / 2;
          Frame q;
          q.o = v3(0, yc + R * sinf(a), zw + R * cosf(a));
          q.t = v3(0, cosf(a), -sinf(a));
          q.b = v3(0, sinf(a), cosf(a));
          q.a = v3(1, 0, 0);
          return q;
        },
        R * PI / 2, .55f, 2);
    Xf q;
    q.x = v3(0, 0, 1);
    q.z = v3(1, 0, 0);
    b.push(q);
    float ro = R + .60f;
    b.ashlar(
        yc + .5f, TOPW[f], -fw, fw,
        [&](float v, Builder::Spans& s) {
          float d = v - yc, a = d < ro ? zw + sqrtf(ro * ro - d * d) : zw - .35f,
                c = v < TOPB[f] ? zw + span + .1f : zw + span * (TOPW[f] - v) / (TOPW[f] - TOPB[f]);
          a = std::min(a, zw + span);
          if (c - a > .05f) s.push_back(v2(a, c));
        },
        .40f, .80f, 1, M_STONE_OUT, M_STONE_OUT);
    b.pop();
    b.lineRun(P.coping, v3(0, TOPB[f] - .02f, zw + span + .05f), v3(0, TOPW[f] - .02f, zw - .30f), v3(1, 0, 0),
              norm(v3(0, span, TOPW[f] - TOPB[f])), .8f);
  }
  // The strip of wall that the flyers lean on
  b.kind = K_BUTTRESS;
  when(b, S_CLR, zone, yTri1, yTop);
  b.ashlar(
      yTri1 + .3f, yTop, WO, zw + .02f, [&](float, Builder::Spans& s) { s.push_back(v2(-.55f, .55f)); }, .44f, 1.1f, 1,
      M_STONE_OUT, M_STONE_OUT);
  b.kind = K_ORNAMENT;
  when(b, S_TOP, zone, yTop, yTop + 6);
  gargoyle(b, v3(0, yTop + .28f, WO + .45f), v3(0, 0, 1));
  pinnacle(b, v3(0, yTop + .6f, WO + .22f), .62f, 1.5f, 2.6f);
  b.mat = M_STONE;
}

// ---------------------------------------------------------------- high vault and roof, over the whole width of the
// vessel
void highRib(Builder& b, float zone) {
  const Profiles& P = prof();
  float w = WI - .36f;
  Arc2 A(w, ySpr, 37.9f - ySpr);
  b.kind = K_RIB;
  b.mat = M_STONE;
  when(b, S_RIB, zone, ySpr, 38.6f);
  b.archRing(P.trans, A, v3(0, 0, 0), v3(0, 0, 1), v3(0, 1, 0), .60f);
}
void highBay(Builder& b, float L, float zone) {
  const Profiles& P = prof();
  float w = WI - .36f;
  VaultSpec v;
  v.c[0] = v3(0, 0, -w);
  v.c[1] = v3(L, 0, -w);
  v.c[2] = v3(L, 0, w);
  v.c[3] = v3(0, 0, w);
  v.y0 = ySpr;
  v.boss = yBoss;
  v.diag = &P.diag;
  v.diagDepth = .52f;
  v.thick = .28f;
  v.bossR = .55f;
  v.course = .30f;
  v.block = .60f;
  VaultEdge wall = {L > 5 ? 4.5f : 6.6f, 37.75f, &P.wallRib, .38f}, tr = {0, 37.9f, nullptr, .66f};
  v.e[0] = wall;
  v.e[2] = wall;
  v.e[1] = tr;
  v.e[3] = tr;
  b.mat = M_STONE;
  ribVault(b, v, zone, S_RIB, S_WEB);
}
void roofBay(Builder& b, float L, float zone, bool) {
  when(b, S_ROOF, zone, yTop, yRidge);
  float ze = 7.75f, y0 = yTop + .6f, rise = yRidge - y0;
  f3 rg = v3(0, yRidge, 0);
  auto beam = [&](f3 a, f3 c, float w, float h) {
    f3 t = norm(c - a), s = fabsf(t.x) > .9f ? v3(0, 0, 1) : v3(1, 0, 0), u = norm(simd_cross(s, t));
    f3 q[8];
    for (int k = 0; k < 8; k++) q[k] = (k & 1 ? c : a) + s * (k & 2 ? w / 2 : -w / 2) + u * (k & 4 ? h / 2 : -h / 2);
    b.hexa(q, .012f);
  };
  b.kind = K_TIMBER;
  b.mat = M_OAK;
  int nt = std::max(1, (int)lroundf(L / 1.85f));
  for (int i = 0; i < nt; i++) {
    float x = L * (i + .5f) / nt;
    f3 X = v3(x, 0, 0);
    bool king = i % 2 == 0;
    for (int e = -1; e <= 1; e += 2) {
      beam(X + v3(0, y0, e * ze), X + rg - v3(0, .3f, 0), .20f, .28f);
      beam(X + v3(0, y0 + .1f, e * (ze - 2.4f)), X + v3(0, y0 + rise * .30f, e * ze * .70f), .18f, .22f);
      if (king) beam(X + v3(0, y0 + rise * .45f, 0), X + v3(0, y0 + rise * .66f, e * ze * .34f), .18f, .20f);
    }
    if (king) {
      beam(X + v3(0, y0 + .15f, -ze), X + v3(0, y0 + .15f, ze), .32f, .36f);
      beam(X + v3(0, y0 + .15f, 0), X + rg, .28f, .28f);
    }
    beam(X + v3(0, y0 + rise * .33f, -ze * .67f), X + v3(0, y0 + rise * .33f, ze * .67f), .20f, .24f);
    beam(X + v3(0, y0 + rise * .66f, -ze * .34f), X + v3(0, y0 + rise * .66f, ze * .34f), .18f, .22f);
  }
  beam(v3(0, yRidge - .1f, 0), v3(L, yRidge - .1f, 0), .24f, .30f);
  int nc = std::max(1, (int)lroundf(L / .92f)), nr = 9;
  for (int e = -1; e <= 1; e += 2) {
    f3 a0 = v3(0, y0 - .15f, e * (ze + .22f)), a1 = v3(0, yRidge + .1f, 0), n = norm(v3(0, ze, e * rise));
    for (int i = 0; i < nc; i++)
      for (int j = 0; j < nr; j++) {
        f3 a = mix(a0, a1, j / (float)nr), c = mix(a0, a1, (j + 1) / (float)nr), q[8], q2[8];
        float xa = i * L / nc, xb = (i + 1) * L / nc;
        for (int k = 0; k < 8; k++) {
          f3 p = (k & 2 ? c : a) + v3(k & 1 ? xb : xa, 0, 0);
          q[k] = p + n * (k & 4 ? .24f + .004f * (nr - j) + (k & 2 ? 0 : .014f) : .20f);
          q2[k] = p + n * (k & 4 ? .20f : .165f);
        }
        b.kind = K_ROOF;
        b.mat = M_LEAD;
        b.hexa(q, .004f);
        if (i % 2 == 0) {
          for (int k = 0; k < 8; k++)
            if (k & 1) q2[k].x = std::min(L, (i + 2) * L / nc);
          b.kind = K_TIMBER;
          b.mat = M_OAK;
          b.hexa(q2, .004f);
        }
      }
    b.kind = K_ROOF;
    b.mat = M_LEAD;
    b.begin();
    for (int i = 0; i < nc; i++)
      b.tube({a0 + n * .26f + v3(i * L / nc, 0, 0), a1 + n * .25f + v3(i * L / nc, 0, 0)}, {v2(.04, .04), v2(.04, .04)},
             6, v3(1, 0, 0), false);
    b.end();
  }
  b.begin();  // ridge crest
  b.tube({v3(0, yRidge + .40f, 0), v3(L, yRidge + .40f, 0)}, {v2(.13, .13), v2(.13, .13)}, 8, v3(0, 0, 1), false);
  for (int i = 0; i < nc; i++) crocket(b, v3((i + .5f) * L / nc, yRidge + .45f, 0), v3(1, 0, 0), v3(0, 1, 0), .55f);
  b.end();
  b.mat = M_STONE;
}
