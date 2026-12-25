// Checks with known answers: the geometry, the sun, the echo against the theory of rooms, the recorded fall, the music
// and the loudness of the live organ.
#include "fall.h"
#include "film.h"
#include "sound.h"
#include "../core/plan.h"
#include <cstdio>
#include <map>
static int wrong = 0;
static void say(const char* what, bool ok, const char* form, double a, double b = 0) {
  if (!ok) wrong++;
  char g[120];
  snprintf(g, sizeof g, form, a, b);
  fprintf(stderr, "  %-74s %s  %s\n", what, ok ? "ok   " : "WRONG", g);
}

static void geometry(const Scene& s) {
  say("the path of the labyrinth visits every quarter ring once", labyrinthRings() == 44, "%.0f of 44",
      labyrinthRings());
  size_t bad = 0, late = 0, laid = 0;
  for (const auto& p : s.pos)
    if (!std::isfinite(p.x + p.y + p.z)) bad++;
  say("every corner of every stone has a place", bad == 0, "%.0f without", bad);
  size_t own = 0, strange = 0;
  for (const Stone& q : s.stones) {
    own += q.vn;
    for (uint32_t k = q.i0; k < q.i0 + q.in; k++) strange += s.idx[k] < q.v0 || s.idx[k] >= q.v0 + q.vn;
  }
  say("each corner belongs to one stone, and no stone uses the corners of another", own == s.pos.size() && !strange,
      "%.0f do", strange);
  for (const Stone& q : s.stones) {
    int g = s.group[q.zone];
    if (g == 0 || g == 2 || g == 3) {
      laid++;
      if (q.t < 0 || q.t > 1) late++;
    }
  }
  say("every stone of the church is laid between the first day and the last", late == 0, "%.0f of %.0f are not", late,
      laid);
  // weight of the drawn stones, from their triangles alone
  double kg = 0;
  for (const Stone& q : s.stones) {
    int g = s.group[q.zone];
    if ((g != 0 && g != 2 && g != 3) ||
        !(q.mat == M_STONE || q.mat == M_STONE_OUT || q.mat == M_WEB || q.mat == M_CARVED))
      continue;
    double v = 0;
    f3 c = q.mid();
    for (uint32_t k = q.i0; k < q.i0 + q.in; k += 3) {
      auto at = [&](uint32_t j) {
        const auto& p = s.pos[s.idx[j]];
        return v3(p.x, p.y, p.z) - c;
      };
      f3 a = at(k), b = at(k + 1), d = at(k + 2), n = simd_cross(b - a, d - a);
      const Prim& P = s.prim[k / 3];
      v += (simd_dot(n, octDecode(P.n[0]) + octDecode(P.n[1]) + octDecode(P.n[2])) < 0 ? -1 : 1) * simd_dot(a, n) / 6;
    }
    kg += v * 2300;
  }
  Network net;
  const bool has = net.load("build/data/church.net");
  say("the stones that are drawn weigh as much as the stones that carry", has && fabs(kg / 1000 / net.tonnes - 1) < .03,
      "%.0f t drawn, %.0f t calculated", kg / 1000, net.tonnes);
  say("nearly all of the weight finds a way to the ground", has && net.missing < 1e-4, "%.5f %% does not",
      net.missing * 100);
}
static void sunAndSky(const Renderer& R) {
  Weather w;
  w.hour = 12;
  auto up = [&](float day) {
    w.day = day;
    return asin(R.sunDirection(w).y) * 180 / M_PI;
  };
  double a = up(172), b = up(355), c = up(80);
  say("noon in June: the sun stands at 90 - 49.4 + 23.4 degrees", fabs(a - 64.04) < .3, "%.2f", a);
  say("noon in December: 90 - 49.4 - 23.4 degrees", fabs(b - 17.16) < .3, "%.2f", b);
  say("noon at the equinox: 90 - 49.4 degrees", fabs(c - 40.6) < 1, "%.2f", c);
}
// Every stone that is laid or on its way is drawn once, and a complete run always holds the same stones: its ray
// structure is kept from picture to picture
static void laying(const Scene& s, const Order& o) {
  std::map<uint32_t, std::vector<uint32_t>> run;
  size_t other = 0, twice = 0, lost = 0, runs = 0;
  std::vector<uint8_t> drawn(o.ord.size());
  for (float T = .001f; T < 1; T += .004f) {
    Stand S;
    const float F = .012f;
    standAt(s, o, T, F, T - .0003f, F, S);
    std::fill(drawn.begin(), drawn.end(), 0);
    uint32_t from = 0;
    for (uint32_t to : S.steady) {
      std::vector<uint32_t> v;
      for (; from < to; from++) v.push_back(S.movers[from].place);
      auto& was = run[v.front()];
      if (was.size() && was != v) other++;
      was = v;
      runs++;
    }
    for (size_t z = 0; z < o.zones.size(); z++)
      for (uint32_t k = 0; k < o.zones[z].cut[S.parts[z]]; k++) drawn[o.zones[z].s0 + k]++;
    for (const Mover& m : S.movers) drawn[m.place]++;
    for (size_t z = 0; z < o.zones.size(); z++) {
      const Order::Zone& q = o.zones[z];
      if (q.group != 5 && z != o.glass() && z != o.flames())
        for (uint32_t k = q.s0; k < q.s0 + q.n; k++) {
          if (drawn[k] > 1) twice++;
          if (drawn[k] != (o.t[k] < T + F)) lost++;
        }
    }
  }
  say("during the work every stone is drawn once, from the start of its flight", !lost && !twice,
      "%.0f wrong, %.0f twice", lost, twice);
  say("a run of flying stones never changes", runs > 100 && !other, "%.0f of %.0f runs", other, runs);
}
// The church opens for the title: every stone is still there until it has vanished, those below the front lie in place,
// and none of them meets the camera. The app does it with fewer triangles
static void opened(const Scene& s, const Order& o) {
  const float MM = .001f;
  size_t wrong = 0, other = 0, moved = 0, flying = 0;
  float near = 1e9f;
  double when = 0;
  std::vector<uint8_t> drawn(o.ord.size());
  for (bool live : {false, true}) {
    std::map<uint32_t, std::vector<uint32_t>> run;
    for (double t = 0; t < theFilm().start(1); t += .1) {
      const Moment m = theFilm().at(t);
      Stand S;
      openAt(s, o, m.open, m.open, live, S);
      std::fill(drawn.begin(), drawn.end(), 0);
      uint32_t from = 0;
      for (uint32_t to : S.steady) {
        std::vector<uint32_t> v;
        for (; from < to; from++) v.push_back(S.movers[from].place);
        auto& was = run[v.front()];
        if (was.size() && was != v) other++;
        was = v;
      }
      for (const Mover& q : S.movers) {
        const Stone& c = s.stones[o.ord[q.place]];
        drawn[q.place]++;
        if (above(m.open, c.mid()) < -MM) {
          moved += !simd_equal(q.now, matrix_identity_float4x4);
          continue;
        }
        flying++;
        if (live) continue;
        const f3 at = simd_make_float3(simd_mul(simd_inverse(q.now), simd_make_float4(m.view.eye, 1)));
        const float d =
            simd_length(q.now.columns[0]) * simd_length(simd_max(simd_max(c.lo - at, at - c.hi), v3(0, 0, 0)));
        if (d < near) {
          near = d;
          when = t;
        }
      }
      for (size_t z = 0; z < o.glass(); z++) {
        const Order::Zone& q = o.zones[z];
        if (q.top.empty()) continue;
        for (uint32_t k = 0; k < q.n; k++) {
          const Stone& c = s.stones[o.ord[q.s0 + k]];
          const bool gone = above(m.open, c.mid()) > (!live ? 75 : c.in == BLOCK * 3 ? 50 : 2) - MM;
          const int n = drawn[q.s0 + k] + (k < q.cut[S.parts[z]]);
          wrong += n > 1 || (n == 0 && !gone);
        }
      }
    }
  }
  say("the church opens: every stone is drawn once until it has vanished", !wrong && flying > 1e6, "%.0f wrong", wrong);
  say("the stones below the front lie in place", !moved, "%.0f moved", moved);
  say("a slice of leaving stones never changes", !other, "%.0f changed", other);
  say("nothing flies into the camera behind the title", near > 1, "nearest %.2f m, at %.2f s", near, when);
}
// The sky lights the church from all sides, but in a fast day only the part before the camera is new in every picture.
// Then the day stands still and the camera turns round: the other side may be a few pictures old, not more
static void skyBehind(Renderer& R) {
  R.stand = Stand();
  R.wholeSky = false;
  R.autoExposure = false;
  R.exposure = .02f;
  R.resize(480, 270, 480, 270, false);
  View v;
  v.eye = v3(0, 400, 0);
  v.at = v3(-100, 510, 0);
  v.fov = 80;
  Weather w;
  w.cloud = .4f;
  w.day = 125;
  auto draw = [&](bool cut, bool shows) {
    id<MTLCommandBuffer> cb = [R.queue commandBuffer];
    Quality q;
    q.accum = shows;
    R.encode(cb, v, w, q, 0, cut);
    [cb commit];
    [cb waitUntilCompleted];
  };
  auto see = [&](bool cut) {
    v.at = v3(100, 510, 0);
    draw(cut, true);
    std::vector<uint8_t> px;
    R.readPixels(px);
    v.at = v3(-100, 510, 0);
    return px;
  };
  auto apart = [](const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
    double d = 0;
    for (size_t i = 0; i < a.size(); i++) d += abs(a[i] - b[i]);
    return d / a.size();
  };
  auto at = [&](int i) {
    w.hour = 9 + i * .06f;
    w.cloudTime = i * .25f;
  };
  const int n = 80;
  R.resetLight();
  at(0);
  const auto first = see(true);
  for (int i = 0; i < n; i++) {
    at(i);
    draw(i == 0, false);
  }
  const auto turned = see(false);
  R.resetLight();
  const auto right = see(true);
  const double all = apart(first, right), left = apart(turned, right);
  say("the sky behind the camera follows a fast day", all > 3 && left < all * .25,
      "%.2f of 255 away, %.2f at the start", left, all);
  R.autoExposure = true;
}
static double eyring(double V, double S, const double alpha[2], const double air[2]) {
  // the decay from -5 to -35 dB of two bands together, as the impulse response measures it
  double T[2];
  for (int b = 0; b < 2; b++) T[b] = 4 * V * 6 * log(10) / (343 * (-S * log(1 - alpha[b]) + 4 * V * air[b]));
  auto level = [&](double t) {
    return 10 * log10((T[0] * pow(10, -6 * t / T[0]) + T[1] * pow(10, -6 * t / T[1])) / (T[0] + T[1]));
  };
  double a = 0, c = 0;
  for (double t = 0; t < 40; t += .001) {
    double d = level(t);
    if (d > -5) a = t;
    if (d > -35) c = t;
  }
  return (c - a) * 2;
}
static void echo(id<MTLDevice> dev, NSString* lib) {
  struct Room {
    const char* what;
    f3 size;
    uint8_t mat;
    double alpha[2];
  };
  static const Room room[] = {
      {"a closed stone room: its echo follows the formula of Eyring", v3(20, 12, 14), M_STONE, {.030, .036}},
      {"a closed timber room: the same", v3(24, 10, 15), M_WOOD, {.100, .080}}};
  const double air[2] = {.0005, .0011};
  for (const Room& q : room) {
    Builder b;
    b.mat = q.mat;
    b.tFixed = 0;
    b.box(v3(0, 0, 0), q.size, 0);
    Scene t;
    t.add(b);
    t.group = {0};
    Renderer R(dev, lib);
    R.setScene(t);
    R.setGlass(4, 4, 0, {});
    R.prepare();
    Impulse h = makeImpulse(R.hear(v3(4, 5, 5), v3(1, 0, 0), 0, v3(14, 4, 9), v3(1, 0, 0), 65536), 1);
    double V = q.size.x * q.size.y * q.size.z,
           S = 2 * (q.size.x * q.size.y + q.size.y * q.size.z + q.size.z * q.size.x), T = eyring(V, S, q.alpha, air);
    say(q.what, fabs(h.t60 / T - 1) < .10, "%.2f s, theory %.2f s", h.t60, T);
  }
}
static void fallen(Fall& fall) {
  const Bay& B = fall.bay;
  std::vector<simd_float4x4> place, last;
  std::vector<uint8_t> moved;
  float fast = 0, low = 1e9f, worst = 0;
  double e0 = 0, before = 0;
  size_t loose = 0, quick = 0, deep = 0, all = 0;
  for (float t = 0; t < fall.length() - .02f; t += .25f) {
    fall.rec.at(t, B, place, moved);
    double e = 0;
    for (size_t i = 1; i < B.body.size(); i++) {
      if (B.body[i].fixed) continue;
      f3 c = B.body[i].c;
      simd_float4 p = simd_mul(place[i], simd_make_float4(c, 1));
      if (!std::isfinite(p.x + p.y + p.z)) {
        loose++;
        continue;
      }
      e += (double)p.y * B.body[i].mass * 9.81;
      if (last.size()) {
        simd_float4 o = simd_mul(last[i], simd_make_float4(c, 1));
        float v = simd_distance(simd_make_float3(p.x, p.y, p.z), simd_make_float3(o.x, o.y, o.z)) / .25f;
        fast = std::max(fast, v);
        if (v > 30) quick++;
      }
    }
    if (t == 0) e0 = e;
    else worst = std::max(worst, (float)((e - before) / fabs(e0)));
    before = e;
    last = place;
  }
  // corner of a block
  auto lowest = [&](const Body& b, float y, simd_quatf q) {
    const f3 up = simd_act(simd_inverse(q), v3(0, 1, 0));
    float l = 1e9f;
    for (uint32_t i = b.box0; i < b.box0 + b.boxN; i++) {
      const Box& o = B.box[i];
      l = std::min(l, y + simd_dot(o.c - b.c, up) - fabsf(simd_dot(o.x, up)) * o.h.x -
                          fabsf(simd_dot(o.y, up)) * o.h.y - fabsf(simd_dot(o.z, up)) * o.h.z);
    }
    return l;
  };
  for (const Record::Frame& f : fall.rec.frame)
    for (size_t k = 0; k < f.id.size(); k++) {
      const Record::Pose& p = f.pose[k];
      const float y =
          lowest(B.body[f.id[k]], p.p[1],
                 simd_normalize(simd_quaternion((float)p.q[0], (float)p.q[1], (float)p.q[2], (float)p.q[3])));
      low = std::min(low, y);
      deep += y < -.02f;
      all++;
    }
  say("no block is lost in the recording", loose == 0, "%.0f lost", loose);
  say("blocks reach the ground, and none dives into it in any picture", low > -.05f && low < .05f,
      "lowest corner %.3f m, %.4f %% of the places deeper than 2 cm", low, 100. * deep / all);
  say("no block is faster than a fall from the vault and a push allow", fast < 40, "%.1f m/s, %.0f values above 30",
      fast, quick);
  say("the height of all blocks together never grows", worst < 1e-4f, "largest gain %.6f of the whole", worst);
}
// Everything that flies in the film of the fall, as the renderer gets it: stones that leave, stones that fall, chips
// and candle crowns
static void clearOfCamera(Renderer& R, const Scene& s, Fall& fall) {
  float near = 1e9f;
  double when = 0;
  size_t seen = 0;
  for (double t = 0; t < theFall().length; t += .05) {
    // the view of the forces draws only a slice of the church
    const Moment m = theFall().at(t);
    if (m.xray > 0) continue;
    fall.show(R, m.fall, m.fall, false);
    for (const Mover& q : R.stand.movers) {
      if (simd_almost_equal_elements(q.now, matrix_identity_float4x4, 1e-4f)) continue;
      const Stone& o = s.stones[R.order->ord[q.place]];
      const f3 at = simd_make_float3(simd_mul(simd_inverse(q.now), simd_make_float4(m.view.eye, 1)));
      const float d =
          simd_length(q.now.columns[0]) * simd_length(simd_max(simd_max(o.lo - at, at - o.hi), v3(0, 0, 0)));
      seen++;
      if (d < near) {
        near = d;
        when = t;
      }
    }
  }
  say("nothing flies into the camera of the film", seen > 1000 && near > .5f, "nearest %.2f m, at %.2f s", near, when);
}
// The ray structures of the moving stones follow them, and stay as they are while nothing moves. Rays must meet the
// same surfaces as in structures that are built new
static void following(Renderer& R, Fall& fall) {
  R.resize(320, 180, 320, 180, false);
  View v;
  v.eye = v3(-48, 27, 2.8f);
  v.at = v3(6, 30, -1.6f);
  v.fov = 74;
  Weather w;
  uint32_t h = 3;
  auto any = [&](float a, float b) {
    h = hash32(h + 0x9e3779b9u);
    return a + (b - a) * (h >> 8) / 16777216.f;
  };
  std::vector<Feeler> rays(40 * 64);
  for (Feeler& q : rays) {
    q = {};
    q.o = {any(-40, -18), any(.05f, 34), any(-7, 7)};
    f3 d = norm(v3(any(-1, 1), any(-1, 1), any(-1, 1)));
    q.d = {d.x, d.y, d.z};
    q.most = 90;
    q.mask = MASK_SOLID;
  }
  auto draw = [&](float t, float before) {
    id<MTLCommandBuffer> cb = [R.queue commandBuffer];
    fall.show(R, t, before, false);
    R.encode(cb, v, w, Quality(), 0, false);
    [cb commit];
    [cb waitUntilCompleted];
  };
  auto meet = [&] {
    std::vector<float> hit;
    for (size_t k = 0; k < rays.size(); k += 64) {
      id<MTLCommandBuffer> cb = [R.queue commandBuffer];
      R.feel(cb, {rays.begin() + k, rays.begin() + k + 64});
      [cb commit];
      [cb waitUntilCompleted];
      for (const Feeler& q : R.felt()) hit.push_back(q.hit);
    }
    return hit;
  };
  auto differ = [](const std::vector<float>& a, const std::vector<float>& b) {
    int n = 0;
    for (size_t i = 0; i < a.size(); i++) n += fabsf(a[i] - b[i]) > .002f;
    return n;
  };
  const float T = 9.4f, F = 1 / 60.f;
  auto built = [&](float t) {
    R.buildNew();
    draw(t, t);
    return meet();
  };
  const auto early = built(T - 40 * F);
  for (int i = 39; i >= 0; i--) draw(T - i * F, T - (i + 1) * F);
  const auto moving = meet();
  for (int i = 0; i < 40; i++) draw(T, T);
  const auto resting = meet();
  const int rested = R.resting;
  draw(T + F, T);
  draw(T, T + F);
  const auto again = meet(), late = built(T);
  say("rays meet falling stones where they are", differ(early, late) > 300 && !differ(moving, late),
      "%.0f of 2560 wrong, %.0f have changed", differ(moving, late), differ(early, late));
  say("and also while the fall is stopped, and after it goes on", !differ(resting, late) && !differ(again, late),
      "%.0f and %.0f wrong", differ(resting, late), differ(again, late));
  say("stopped stones cost no work: every group rests", rested == (int)R.stand.steady.size() + 1, "%.0f of %.0f",
      rested, R.stand.steady.size() + 1);
}
// The same during the work, where groups of flying stones appear and vanish. The triangles hold the numbers of their
// stones: a ray must also learn which stone it met.
// less: the first group leaves the list while the others rest, so that all their numbers change
static void working(Renderer& R, const Scene& s) {
  R.resize(320, 180, 320, 180, false);
  Moment last;
  uint32_t h = 5;
  auto any = [&](float a, float b) {
    h = hash32(h + 0x9e3779b9u);
    return a + (b - a) * (h >> 8) / 16777216.f;
  };
  size_t wrongs = 0, met = 0;
  int rested = 0;
  auto draw = [&](float work, bool less = false) {
    Moment m;
    m.work = work;
    m.view.eye = v3(60, 40, 90);
    m.view.at = v3(0, 15, 0);
    id<MTLCommandBuffer> cb = [R.queue commandBuffer];
    present(R, s, nullptr, cb, m, last, true);
    if (Stand& S = R.stand; less && S.steady.size()) {
      const uint32_t n = S.steady[0];
      S.movers.erase(S.movers.begin(), S.movers.begin() + n);
      S.steady.erase(S.steady.begin());
      for (uint32_t& e : S.steady) e -= n;
    }
    R.encode(cb, m.view, m.weather, Quality(), 0, false);
    [cb commit];
    [cb waitUntilCompleted];
    last = m;
    rested += R.resting;
  };
  auto box = [&](const Mover& m) -> const Stone& { return s.stones[R.order->ord[m.place]]; };
  auto meet = [&] {
    const auto& M = R.stand.movers;
    if (M.empty()) return;
    std::vector<Feeler> q(64);
    for (Feeler& f : q) {
      const Mover& m = M[(size_t)any(0, M.size() - .01f)];
      f3 c = simd_mul(m.now, simd_make_float4(box(m).mid(), 1)).xyz, d = norm(v3(any(-1, 1), any(-1, 1), any(-1, 1))),
         o = c + d * 4;
      f = {};
      f.o = {o.x, o.y, o.z};
      f.d = {-d.x, -d.y, -d.z};
      f.most = 8;
      f.mask = MASK_SOLID;
    }
    id<MTLCommandBuffer> cb = [R.queue commandBuffer];
    R.feel(cb, q);
    [cb commit];
    [cb waitUntilCompleted];
    for (const Feeler& f : R.felt())
      if (f.hit >= 0 && f.moves) {
        met++;
        if (f.stone >= M.size()) {
          wrongs++;
          continue;
        }
        const Mover& m = M[f.stone];
        f3 p = v3(f.o.x, f.o.y, f.o.z) + v3(f.d.x, f.d.y, f.d.z) * f.hit,
           at = simd_mul(simd_inverse(m.now), simd_make_float4(p, 1)).xyz;
        if (!simd_all(at > box(m).lo - .02f) || !simd_all(at < box(m).hi + .02f)) wrongs++;
      }
  };
  for (float w : {.12f, .35f, .62f, .90f}) {
    for (int i = 0; i < 120; i++) {
      draw(w);
      w += 1 / 4800.f;
      if (i % 4 == 0) meet();
    }
    for (int i = 0; i < 20; i++) draw(w);
    for (int i = 0; i < 4; i++) meet();
    for (int i = 0; i < 2; i++) {
      draw(w, true);
      for (int j = 0; j < 4; j++) meet();
    }
  }
  say("during the work a ray knows which stone it met", met > 2000 && !wrongs && rested > 0, "%.0f of %.0f wrong",
      wrongs, met);
}
// A stone starts its flight small, like a chip of the fall. It must have light all the same
static void starting(Renderer& R, const Scene& s) {
  R.resize(480, 270, 480, 270, false);
  Moment last;
  std::vector<uint8_t> px;
  size_t black = 0, small = 0;
  for (float from : {.35f, .62f})
    for (int i = 0; i < 24; i++) {
      @autoreleasepool {
        Moment m;
        m.work = from + i / 4800.f;
        m.view.eye = v3(150, 70, 200);
        m.view.at = v3(0, 15, 0);
        m.view.fov = 30;
        id<MTLCommandBuffer> cb = [R.queue commandBuffer];
        present(R, s, nullptr, cb, m, last, true);
        R.encode(cb, m.view, m.weather, Quality(), 0, i == 0);
        [cb commit];
        [cb waitUntilCompleted];
        last = m;
        if (i < 8) continue;
        R.readPixels(px);
        for (size_t k = 0; k < px.size(); k += 4) black += px[k] + px[k + 1] + px[k + 2] < 24;
        for (const Mover& q : R.stand.movers) small += simd_length(q.now.columns[0].xyz) < .5f;
      }
    }
  // single rays without light make a few. Without the light of the stones there are 689
  say("a stone that starts its flight is small, but it has light", small > 1000 && black < 60,
      "%.0f black points in 32 pictures", black);
}
// Who drags the fall to a late moment sees air that does not know its first seconds. That air must not come back later
// in place of the right one
static void airAgain(Renderer& R, Fall& fall) {
  auto go = [&](float t) {
    do {
      @autoreleasepool {
        id<MTLCommandBuffer> cb = [R.queue commandBuffer];
        fall.follow(R, cb, t);
        [cb commit];
        [cb waitUntilCompleted];
      }
    } while (fall.air() < t - 1e-3f);
  };
  auto dust = [&] {
    id<MTLTexture> t = R.dust->state();
    const size_t row = t.width * 8, layer = row * t.height;
    id<MTLBuffer> b = [R.dev newBufferWithLength:layer * t.depth options:MTLResourceStorageModeShared];
    id<MTLCommandBuffer> cb = [R.queue commandBuffer];
    id<MTLBlitCommandEncoder> e = [cb blitCommandEncoder];
    [e copyFromTexture:t
                     sourceSlice:0
                     sourceLevel:0
                    sourceOrigin:MTLOriginMake(0, 0, 0)
                      sourceSize:MTLSizeMake(t.width, t.height, t.depth)
                        toBuffer:b
               destinationOffset:0
          destinationBytesPerRow:row
        destinationBytesPerImage:layer];
    [e endEncoding];
    [cb commit];
    [cb waitUntilCompleted];
    double all = 0;
    const __fp16* v = (const __fp16*)b.contents;
    for (size_t i = 3; i < layer * t.depth / 2; i += 4) all += v[i];
    return all;
  };
  // at a whole second, where the air is kept
  const float T = 12;
  fall.follow(R, [R.queue commandBuffer], 0);
  go(T);
  const double thin = dust();
  for (float t = 0; t < T; t += .036f) go(t);
  go(T);
  const double right = dust();
  go(T + .5f);
  go(T);
  const double back = dust();
  say("after a jump back the air is the same as it was", fabs(back / right - 1) < 1e-4 && fabs(thin / right - 1) > .02,
      "%.4f of the dust; without the first seconds %.3f", back / right, thin / right);
}
static void music() {
  Song song;
  std::vector<Tone> tone;
  perform(song, &tone);
  perform(song);
  auto peak = [](const Wave& w) {
    float p = 0;
    for (float x : w) p = std::isfinite(x) ? std::max(p, fabsf(x)) : 1e9f;
    return p;
  };
  double p = std::max({peak(song.organ), peak(song.choirN), peak(song.choirS)});
  say("the music has tones, and none of them is broken", tone.size() > 100 && p > 0 && p < 1e6,
      "%.0f organ keys, highest value %.2f", tone.size(), p);
  Hall h;
  Impulse one;
  one.l.assign(4800, 0);
  one.l[0] = 3;
  one.r = one.l;
  h.room(Hall::ORGAN, one);
  h.levelPipes(LOUD_PIPES);
  h.draw((1 << STOPS) - 1);
  for (int m : {36, 43, 48, 52, 55, 60, 64, 67, 72, 76, 79, 84}) h.key(m, true);
  Wave l(SR * 3), r(l.size());
  h.run(l.data(), r.data(), (int)l.size());
  double q = std::max(peak(l), peak(r));
  say("twelve keys with all stops: the limiter holds the level", q <= .8905 && q > .5, "peak %.3f, limit 0.89", q);
}
int check(Renderer& R, id<MTLDevice> dev, NSString* lib, const Scene& s, Fall* fall) {
  geometry(s);
  laying(s, *R.order);
  opened(s, *R.order);
  sunAndSky(R);
  skyBehind(R);
  working(R, s);
  starting(R, s);
  echo(dev, lib);
  if (fall) {
    fallen(*fall);
    fall->ready(R);
    clearOfCamera(R, s, *fall);
    following(R, *fall);
    airAgain(R, *fall);
  } else say("the recording belongs to the building", false, "", 0);
  music();
  fprintf(stderr, "%d wrong\n", wrong);
  return wrong != 0;
}
