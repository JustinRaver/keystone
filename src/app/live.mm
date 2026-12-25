#include "live.h"
#include "../core/plan.h"
#include "../render/mixer.h"
#include <pthread.h>

const std::vector<Place>& places() {
  static const std::vector<Place> P = {
      {"West front", v3(-131, 1.8f, 30), v3(-62, 28, 0), 62, 16.4f, 170},
      {"Nave", v3(-55, 1.8f, 1.6f), v3(0, 14, -.4f), 66, 10.4f, 125},
      {"Crossing", v3(-1.6f, 1.7f, -3), v3(.2f, 34, .8f), 80, 10.4f, 160},
      {"Choir", v3(8, 2.6f, 1.6f), v3(29, 6.5f, 0), 62, 8.2f, 125},
      {"Rose window", v3(-24, 3, 1.5f), v3(-60, 18.5f, 0), 60, 10.8f, 125},
      {"Organ loft", v3(-45, 20.5f, -3.4f), v3(-60, 19.5f, .4f), 62, 11.0f, 80},
      {"Painted glass", v3(-34.5f, 4.8f, -8.4f), v3(-29.6f, 7.8f, -14.6f), 60, 11.0f, 160},
      {"Under the vault", v3(-48, 27, 2.8f), v3(6, 30, -1.6f), 74, 10.4f, 125},
      {"Flying buttresses", v3(24, 39, 50), v3(-12, 28, 7), 54, 16.3f, 112},
      {"Over the choir", v3(98, 38, -44), v3(14, 22, 0), 46, 8.4f, 160},
      {"From the hill", v3(-300, 74, -150), v3(-14, 28, 0), 38, 18.9f, 170},
      {"South street", v3(-11.5f, 1.8f, 62), v3(-14, 20, 8), 66, 13.6f, 125}};
  return P;
}
// What a picture leaves out to hold the pace. inner: pixels of the window for each traced point, in both directions.
// shown: the same for each pixel of the picture, because the noise filter makes it at most three times finer. fresh:
// the share of the sky and of the light between the walls that it renews. The steps from SMALL on are for small chips
struct Step {
  float inner, shown, fresh;
};
static const Step STEP[] = {{1, 1, 1},    {1.25f, 1, 1}, {1.5f, 1, 1},        {1.8f, 1, 1},      {2.2f, 1, 1},
                            {2.6f, 1, 1}, {3, 1, 1},     {3.75f, 1.25f, .5f}, {4.5f, 1.5f, .25f}};
static const int STEPS = sizeof STEP / sizeof *STEP, SMALL = 7;
// even and rounded up: the noise filter does not exist for a factor above 3, nor below 1
static int even(float size) { return ((int)ceilf(size - 1e-3f) + 1) & ~1; }

Live::Live(CAMetalLayer* l, Speaker* s, NSString* f) : layer(l), sound(s), files(f) {}
Live::~Live() {
  stop();
  dispatch_group_wait(rest, DISPATCH_TIME_FOREVER);
}
void Live::start() {
  thread = std::thread([this] {
    pthread_setname_np("Pictures");
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
    run();
  });
}
void Live::stop() {
  quit = true;
  if (thread.joinable()) thread.join();
}

// ---------------------------------------------------------------- loading
void Live::load() {
  loading = "Cutting the stones";
  loaded = .05f;
  buildCathedral(scene, "");
  if (quit) return;
  loading = "Laying them in order";
  loaded = .30f;
  R.reset(new Renderer(layer.device, [files stringByAppendingPathComponent:@"keystone.metallib"]));
  NSArray<NSString*>* args = NSProcessInfo.processInfo.arguments;
  if ([args containsObject:@"--small"]) R->roomy = false;
  if (const NSUInteger i = [args indexOfObject:@"--slow"]; i != NSNotFound && i + 1 < args.count)
    slow = std::max(1, args[i + 1].intValue);
  R->setScene(scene);
  if (quit) return;
  loading = "Painting the windows";
  loaded = .55f;
  std::vector<std::vector<uint8_t>> px;
  paintGlass(2048, 2048, px);
  R->setGlass(2048, 2048, (int)px.size(), px);
  if (quit) return;
  loading = "Raising the church";
  loaded = .75f;
  R->prepare();
  R->shedLand();
  if (quit) return;
  for (auto& q : scene.stones) {
    int g = scene.group[q.zone];
    if (g == 0 || g == 2 || g == 3) laidAt.push_back(q.t);
  }
  std::sort(laidAt.begin(), laidAt.end());
  [sound openFilm:[files stringByAppendingPathComponent:@"song.m4a"]];
  loaded = 1;
  // The rest arrives while the film already runs
  dispatch_group_async(rest, dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
    @autoreleasepool {
      NSString* d = files;
      auto name = [&](const char* n) { return [d stringByAppendingPathComponent:@(n)]; };
      Hall* h = sound.hall;
      if (net.load([name("church.net") UTF8String])) netReady = true;
      if (quit) return;
      h->part(Hall::ORGAN, readMono(name("organ.m4a")));
      h->part(Hall::CHOIR_N, readMono(name("choir-north.m4a")));
      h->part(Hall::CHOIR_S, readMono(name("choir-south.m4a")));
      h->part(Hall::WORK, readMono(name("work.m4a")));
      h->air(readMono(name("air-left.m4a")), readMono(name("air-right.m4a")));
      if (quit) return;
      auto f = std::make_unique<Fall>();
      if (f->open(scene, *R->order, [name("fall.rec") UTF8String])) {
        h->part(Hall::STONES, readMono(name("stones.m4a")));
        fall = std::move(f);
        fallReady = true;
      } else NSLog(@"fall.rec is missing, or it belongs to another plan of the church");
    }
  });
}

// ---------------------------------------------------------------- the camera
void Live::move(float dt) {
  const uint32_t k = held;
  const bool film = w.panel == P_FILM;
  auto found = R->felt();
  const Feeler* F = found.size() >= 23 ? found.data() : nullptr;
  if (F) {
    float d = 0;
    for (int i = 17; i < 23; i++) d += std::min(80.f, F[i].hit < 0 ? 80 : F[i].hit) / 6;
    wide += (d - wide) * (1 - expf(-dt * 2.5f));
  }
  if (film) return;
  const float turn = 1 - expf(-dt / .055f);
  w.yaw += (w.yawTo - w.yaw) * turn;
  w.pitch += (w.pitchTo - w.pitch) * turn;
  w.fov += (w.fovTo - w.fov) * (1 - expf(-dt / .12f));
  w.roll *= expf(-dt / .5f);
  f3 fw = w.ahead(), side = v3(-sinf(w.yaw), 0, cosf(w.yaw)), up = v3(0, 1, 0);
  if (w.walks) fw = v3(cosf(w.yaw), 0, sinf(w.yaw));
  f3 go =
      fw * (float)((k & AHEAD ? 1 : 0) - (k & BACK ? 1 : 0)) + side * (float)((k & RIGHT ? 1 : 0) - (k & LEFT ? 1 : 0));
  if (!w.walks) go += up * (float)((k & UP ? 1 : 0) - (k & DOWN ? 1 : 0));
  float s = w.walks ? 2.4f : clampf(wide * .55f, 2.0f, 34);
  if (k & FAST) s *= 3;
  f3 want = simd_length(go) > 0 ? norm(go) * s : v3(0, 0, 0);
  w.speed += (want - w.speed) * (1 - expf(-dt / .16f));
  float roll = scroll.exchange(0);
  if (roll) {
    float x = clampf(roll * .004f, -1.5f, 1.5f);
    w.speed += fw * (x * s * 1.6f);
  }
  w.eye += w.speed * dt;
  if (w.walks && F) {
    for (int i = 1; i < 17; i++)
      if (F[i].hit >= 0 && F[i].hit < .42f) {
        f3 d = v3(F[i].d.x, F[i].d.y, F[i].d.z);
        float in = simd_dot(w.speed, d);
        if (in > 0) {
          w.speed -= d * in;
          w.eye -= d * (in * dt);
        }
        w.eye -= d * ((.42f - F[i].hit) * .35f);
      }
    float h = F[0].hit;
    if (h < 0) {
      w.sink = std::max(-30.f, w.sink - 9.8f * dt);
      w.eye.y += w.sink * dt;
    } else {
      float want = F[0].o.y - h + 1.68f, gap = want - w.eye.y;
      if (gap < -.6f) {
        w.sink = std::max(-30.f, w.sink - 9.8f * dt);
        w.eye.y = std::max(want, w.eye.y + w.sink * dt);
      } else {
        w.sink = 0;
        w.eye.y += gap * (1 - expf(-dt / .09f));
      }
    }
  }
  // the land falls away from the church
  w.eye.x = clampf(w.eye.x, -900, 900);
  w.eye.z = clampf(w.eye.z, -900, 900);
  w.eye.y = clampf(w.eye.y, groundAt(w.eye.x, w.eye.z) + .25f, 400);
}
Moment Live::moment(const World& w, float inside) const {
  if (w.panel == P_FILM) {
    Moment m = (w.reel ? theFall() : theFilm()).at(w.film);
    m.fade *= 1 - std::min(1.f, w.dark);
    return m;
  }
  // by the height of the sun, so the season counts
  Moment m;
  m.view.eye = w.eye;
  m.view.at = w.eye + w.ahead();
  m.view.fov = w.fov;
  m.view.roll = w.roll;
  m.weather = w.sky;
  m.work = w.work;
  m.flight = .011f;
  m.fade = 1 - std::min(1.f, w.dark);
  const float up = asinf(clampf(R->sunDirection(w.sky).y, -1, 1)) * 57.3f, night = 1 - smooth(-7, -1, up),
              dusk = (1 - night) * (1 - smooth(2, 9, up));
  m.neutral = mix(mix(mix(.42f, .64f, dusk), .30f, night), mix(.70f, .20f, night), inside);
  m.ev = mix(mix(0, -.6f, night), mix(.30f, .05f, night), inside);
  m.xray = w.xray;
  m.front = w.front;
  m.sliceX = w.sliceX;
  m.sliceW = mix(130, 1.7f, w.thin);
  m.rest = mix(1, .07f, w.thin);
  m.fall = w.taken ? w.fall : -1000;
  return m;
}

// ---------------------------------------------------------------- the stone under the pointer
uint32_t Live::stoneAt(f3 p, float T) const {
  // of the land and the town only the boxes are left: there the smallest box counts
  uint32_t best = ~0u, away = ~0u;
  float least = .03f, small = 1e30f;
  const f3 e = v3(.02f, .02f, .02f);
  const Order& o = *R->order;
  for (uint32_t i = 0; i < o.ord.size(); i++) {
    const Stone& q = scene.stones[o.ord[i]];
    if (simd_any(p < q.lo - e) || simd_any(p > q.hi + e) || (T < 1.5f && (q.t > T || q.t2 < T)) ||
        (T > 1.5f && scene.group[q.zone] >= 5))
      continue;
    if (i >= o.end()) {
      const f3 s = q.hi - q.lo;
      if (s.x * s.y * s.z < small) {
        small = s.x * s.y * s.z;
        away = i;
      }
      continue;
    }
    for (uint32_t k = o.tri[i]; k < o.tri[i + 1]; k++) {
      auto at = [&](uint32_t j) {
        const auto& v = scene.pos[scene.idx[k * 3 + j]];
        return v3(v.x, v.y, v.z);
      };
      f3 a = at(0), b = at(1), c = at(2), n = simd_cross(b - a, c - a);
      float l = simd_length(n);
      if (l < 1e-10f) continue;
      n /= l;
      float h = fabsf(simd_dot(p - a, n));
      if (h >= least) continue;
      f3 q0 = p - n * simd_dot(p - a, n);
      auto in = [&](f3 x, f3 y) { return simd_dot(simd_cross(y - x, q0 - x), n) >= -2e-3f; };
      if (in(a, b) && in(b, c) && in(c, a)) {
        least = h;
        best = i;
      }
    }
  }
  return best == ~0u ? away : best;
}
static std::string count(double n) {
  NSNumberFormatter* f = [NSNumberFormatter new];
  f.numberStyle = NSNumberFormatterDecimalStyle;
  f.locale = [NSLocale localeWithLocaleIdentifier:@"en_US"];
  f.maximumFractionDigits = n < 10 ? 1 : 0;
  return [f stringFromNumber:@(n)].UTF8String;
}
static std::string weightOf(double kg) {
  return kg >= 950 ? count(kg / 1000) + " t" : count(std::max(1.0, kg)) + " kg";
}
void Live::describe(uint32_t i, f3 p) {
  tag = Tag();
  if (i == ~0u) return;
  const Order& o = *R->order;
  const Stone& q = scene.stones[o.ord[i]];
  int g = scene.group[q.zone];
  tag.on = true;
  tagAt = p;
  tagLaid = q.t;
  static const char* NAME[] = {"Wall stone",
                               "Pier stone",
                               "Voussoir of an arch",
                               "Rib stone",
                               "Stone of a vault",
                               "Buttress stone",
                               "Stone of a flying buttress",
                               "Window tracery",
                               "Painted glass",
                               "Roof lead",
                               "Roof timber",
                               "Floor slab",
                               "Carving",
                               "Furniture",
                               "Ground",
                               "House in the town",
                               "Scaffold"};
  tag.name = NAME[q.kind];
  if (g == 1 || q.kind == K_LAND || q.kind == K_TOWN) return;
  bool stone = q.mat == M_STONE || q.mat == M_STONE_OUT || q.mat == M_WEB || q.mat == M_CARVED || q.mat == M_FLOOR ||
               q.mat == M_FLOOR_DARK;
  if (q.kind == K_ROOF && q.mat != M_LEAD) tag.name = "Roof";
  if (g == 4) tag.name = q.mat == M_PIPE ? "Organ pipe" : q.mat == M_WAX || q.mat == M_FLAME ? "Candle" : "Furniture";
  double vol = 0;
  f3 c = q.mid();
  for (uint32_t k = o.tri[i]; k < o.tri[i + 1]; k++) {
    auto at = [&](uint32_t j) {
      const auto& v = scene.pos[scene.idx[k * 3 + j]];
      return v3(v.x, v.y, v.z) - c;
    };
    f3 a = at(0), b = at(1), d = at(2), n = simd_cross(b - a, d - a);
    const Prim& P = scene.prim[k];
    float s = simd_dot(n, octDecode(P.n[0]) + octDecode(P.n[1]) + octDecode(P.n[2])) < 0 ? -1 : 1;
    vol += s * simd_dot(a, n) / 6;
  }
  if (stone && vol > 1e-5) tag.what = weightOf(vol * 2300) + " of limestone";
  if (g == 0 || g == 2 || g == 3) {
    size_t r = std::lower_bound(laidAt.begin(), laidAt.end(), q.t) - laidAt.begin();
    tag.what += (tag.what.empty() ? "laid as number " : ", laid as number ") + count(r + 1);
  }
  if (netSet) {
    float least = .004f, kN = 0;
    for (auto& x : net.press) {
      float d = simd_distance(q.mid(), v3(x.mid[0], x.mid[1], x.mid[2]));
      if (d < least) {
        least = d;
        kN = x.kN;
      }
    }
    if (kN > .05f) tag.load = weightOf(kN * 1000 / 9.81) + " press down on it";
  }
}

// ---------------------------------------------------------------- sound
void Live::echo(id<MTLCommandBuffer> cb) {
  // listens again after the listener has moved: the sound goes some reflections further with each picture, then the new
  // room fades in
  // other sources, or nobody listens: the round has no use any more
  const float work = w.panel == P_FILM ? 2 : w.work;
  const float fell = std::max(last.fall, -1.f);
  const f3 look = w.ahead();
  const bool live = w.panel != P_FILM || w.reel == 1;
  if (round && (!live || falls() != heardFalls)) {
    round.reset();
    heardFrom = v3(1e9f, 0, 0);
  }
  if (!live) return;
  if (!round) {
    if (making > 0 || (simd_distance(w.eye, heardFrom) < .6f && simd_dot(look, heardLook) > .95f &&
                       fabsf(work - heardWork) < .012f && fabsf(fell - heardFall) < .7f && falls() == heardFalls))
      return;
    // only what can be heard now
    heardFrom = w.eye;
    heardLook = look;
    heardWork = work;
    heardFall = fell;
    heardFalls = falls();
    round = std::make_unique<Round>();
    auto& from = round->source;
    if (heardFalls) from = {Hall::ORGAN, Hall::STONES};
    else if (work < 1) from = {Hall::ORGAN, Hall::CHOIR_N, Hall::CHOIR_S, Hall::WORK};
    else from = {Hall::ORGAN, Hall::CHOIR_N, Hall::CHOIR_S};
    for (int s : from) round->ears.push_back(R->listen(SRC[s], FACE[s], NARROW[s], w.eye, look, 18432));
  }
  R->listenMore(cb, round->ears, 17);
  if (!round->ears[0].done()) return;
  std::shared_ptr<Round> done(round.release());
  making = (int)done->ears.size();
  Hall* hall = sound.hall;
  auto* left = &making;
  auto* say = &t60;
  [cb addCompletedHandler:^(id<MTLCommandBuffer>) {
    for (size_t i = 0; i < done->ears.size(); i++)
      dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        const int s = done->source[i];
        Impulse h = makeImpulse(Renderer::heard(done->ears[i]), s + 1);
        hall->room((Hall::Source)s, h);
        if (s == (done->ears.size() == 2 ? Hall::ORGAN : Hall::CHOIR_N)) *say = h.clarity < 11 ? h.t60 : 0;
        (*left)--;
      });
  }];
}
void Live::levels() {
  Hall* h = sound.hall;
  const bool film = w.panel == P_FILM, falling = falls(), sings = !film && w.music && !falling;
  const float outside = 1 - inside, lift = mix(1.f, LIFT, outside);
  float open = w.work < 1.5f ? 1 : outside;
  h->level(Hall::ORGAN, sings ? LOUD_ORGAN * lift : 0);
  h->level(Hall::CHOIR_N, sings ? LOUD_CHOIR * lift : 0);
  h->level(Hall::CHOIR_S, sings ? LOUD_CHOIR * lift : 0);
  h->level(Hall::STONES, falling ? LOUD_STONES * lift : 0);
  h->level(Hall::WORK, !film && w.work < 1 ? LOUD_WORK * lift * (w.building ? 1 : .35f) : 0);
  h->levelPipes(LOUD_PIPES * lift);
  h->levelAir(film && w.reel == 0 ? 0 : .10f + .40f * open);
  Moment n = last;
  bool runs = film ? w.plays : w.falls;
  float rate = film ? (w.reel && n.shot < theFall().shots()
                           ? (n.fall - (float)theFall().at(std::max(0.0, w.film - .05)).fall) / .05f
                           : 0)
                    : w.rate;
  h->fallAt(film ? n.fall : w.fall, runs && falling ? std::max(0.f, rate) : 0);
}

// ---------------------------------------------------------------- one picture
void Live::frame() {
  // a covered window is not held to the pace of the display
  {
    double left = before + 1 / 75. - CACurrentMediaTime();
    if (left > 0 && left < .1) usleep((useconds_t)(left * 1e6));
  }
  dispatch_semaphore_wait(flight, DISPATCH_TIME_FOREVER);
  {
    std::vector<std::function<void(World&)>> q;
    std::string path;
    int W, H;
    double when;
    {
      std::lock_guard<std::mutex> g(m);
      q.swap(wishes);
      path.swap(picturePath);
      W = wantW;
      H = wantH;
      when = sized;
    }
    for (auto& f : q) f(w);
    if (path.size() && R) {
      Moment n = moment(w, inside);
      note = "Calculating the picture";
      {
        std::lock_guard<std::mutex> g(m);
        said.note = note;
      }
      dispatch_semaphore_signal(flight);
      for (int i = 0; i < 2; i++) dispatch_semaphore_wait(flight, DISPATCH_TIME_FOREVER);
      dispatch_semaphore_signal(flight);
      last = n;
      note = (savePicture(n, path) ? "Saved: " : "This picture could not be saved: ") + path;
      noteAt = before = CACurrentMediaTime();
      outW = 0;
    }
    if (W > 0 && (outW == 0 || ((W != outW || H != outH) && CACurrentMediaTime() - when > .15))) {
      outW = W;
      outH = H;
      dispatch_semaphore_wait(flight, DISPATCH_TIME_FOREVER);
      dispatch_semaphore_signal(flight);
      while (step < SMALL - 1 && W / STEP[step].inner * (H / STEP[step].inner) > 640e3f) step++;
      resize();
      arrived();
    }
  }
  if (outW == 0) {
    dispatch_semaphore_signal(flight);
    usleep(8000);
    return;
  }
  double t = CACurrentMediaTime();
  float real = clampf((float)(t - before), 1 / 240.f, 1 / 12.f);
  before = t;
  dt += (real - dt) * .2f;
  clock += dt;
  if (netReady.exchange(false)) {
    R->setNetwork(net.strut, -40.5f, -18.3f);
    netSet = true;
  }
  if (fallReady.exchange(false)) {
    fall->ready(*R);
    fallSet = true;
  }
  // the dark moment between two places
  if (w.go >= 0 || w.goPanel >= 0 || w.goFilm >= 0) {
    w.dark = std::min(1.f, w.dark + dt / .20f);
    if (w.dark >= 1) {
      arrived();
      if (w.go >= 0) {
        const Place& p = places()[w.go];
        if (w.panel == P_FILM) {
          w.panel = P_LIGHT;
          w.forces = w.slice = w.taken = false;
          if (w.work < 1.5f) w.work = 2;
        }
        w.eye = p.eye;
        w.fov = w.fovTo = p.fov;
        w.roll = 0;
        w.speed = v3(0, 0, 0);
        w.sink = 0;
        w.aim(p.at);
        if (p.eye.y > 3) w.walks = false;
        w.over = false;
        if (!w.lit) {
          w.sky = Weather();
          w.sky.cloud = .15f;
          w.sky.hour = p.hour;
          w.sky.day = p.day;
          w.hourTo = -1;
        }
      }
      if (w.goPanel >= 0) w.panel = w.goPanel;
      if (w.goFilm >= 0) {
        w.film = w.goFilm;
        if (w.reel == 0 && w.panel == P_FILM) {
          [sound pauseFilm];
          if (w.plays) [sound playFilmFrom:w.film];
        }
      }
      w.go = w.goPanel = -1;
      w.goFilm = -1;
      cut = true;
      w.dark = 1.3f;
      R->resetLight();
    }
  } else w.dark = std::max(0.f, w.dark - dt / .45f);
  const bool film = w.panel == P_FILM;
  const Film& F = w.reel ? theFall() : theFilm();
  [sound start];
  if (film) {
    if (w.reel == 0) {
      if (w.over) sound.hall->seek(0);
      if (w.plays && !sound.filmPlays) [sound playFilmFrom:w.film];
      if (!w.plays && sound.filmPlays) [sound pauseFilm];
    } else if (sound.filmPlays) [sound pauseFilm];
    // the film hands the church over
    if (w.plays) {
      w.film += dt;
      if (w.reel == 0 && sound.filmPlays) {
        double a = [sound filmTime];
        if (a > 0) {
          double e = a - w.film;
          w.film += fabs(e) > .2 ? e : e * .04;
        }
      }
    }
    if (w.goFilm < 0 && w.film >= F.length) {
      w.film = 0;
      w.plays = false;
      w.go = 1;
      w.goPanel = w.reel ? P_WEIGHT : P_LIGHT;
      w.over = true;
    }
  } else if (sound.filmPlays) {
    double at = [sound filmTime];
    [sound pauseFilm];
    sound.hall->seek(at);
  }
  if (film || w.work > 1.5f) w.building = false;
  if (w.building) {
    w.work += w.pace * dt;
    if (w.work >= 1) {
      w.work = 2;
      w.building = false;
    }
  }
  if (w.hourTo >= 0) {
    float way = w.hourTo - w.sky.hour;
    w.sky.hour += clampf(way, -dt * 2.4f, dt * 2.4f);
    if (fabsf(way) < dt * 2.4f) w.hourTo = -1;
  }
  if (w.work < 1.5f) w.taken = false;
  if (w.taken && !fallSet) w.taken = false;
  if (!w.taken) {
    w.fall = -Fall::LEAVE;
    w.falls = false;
  } else if (w.falls) {
    w.fall += dt * w.rate;
    if (w.fall >= fall->length() - .02f) {
      w.fall = fall->length() - .02f;
      w.falls = false;
    }
  }
  if (!film) {
    const float goal = w.forces && w.work > 1.5f ? 1 : 0;
    if (w.forces && w.xray < .02f) w.front = 62;
    w.xray += clampf(goal - w.xray, -dt / .8f, dt / .8f);
    if (w.xray > .5f) w.front = std::max(-8.f, w.front - dt * 22);
    w.thin += clampf((w.slice ? 1.f : 0.f) - w.thin, -dt / .7f, dt / .7f);
  }
  move(dt);
  {
    f3 e = film ? F.at(w.film).view.eye : w.eye;
    float a = smooth(-62.5f, -59, e.x) * (1 - smooth(48, 51, e.x)) *
              (1 - smooth(16, 18, fabsf(e.z) - (fabsf(e.x) < 9 ? 11.f : 0.f))) * (1 - smooth(38, 41, e.y));
    inside = a;
  }
  ripples();
  Moment n = moment(w, inside);
  if (film) {
    World& v = w;
    v.eye = n.view.eye;
    v.aim(n.view.at);
    v.fov = v.fovTo = n.view.fov;
    v.roll = n.view.roll;
    v.sky = n.weather;
    v.work = n.work;
    v.xray = n.xray;
    v.forces = n.xray > .5f;
    v.front = n.front;
    v.slice = n.sliceW < 50;
    v.thin = v.slice ? 1 : 0;
    if (v.slice) v.sliceX = n.sliceX;
    v.taken = n.fall > -900;
    if (v.taken) v.fall = n.fall;
    v.speed = v3(0, 0, 0);
  }
  {
    // the view of the forces costs about three times as much for each point, because its rays go through every stone.
    // coming: how much of it begins in the next second
    const Moment s = film ? F.at(std::min(w.film + 1, F.length - .1)) : n;
    coming = s.shot != n.shot ? 0 : std::max(0.f, (film ? s.xray : w.forces && w.work > 1.5f ? 1 : 0) - n.xray);
  }
  if (film && n.shot != last.shot) {
    cut = true;
    arrived();
    meet(*R, F, n);
  }
  if (film && w.plays) foresee(*R, F, n);
  id<MTLCommandBuffer> cb = [R->queue commandBuffer];
  present(*R, scene, fallSet ? fall.get() : nullptr, cb, n, cut ? n : last, true);
  R->profile = ++pictures % 17 == 0;  // not 16: the sky may come with every second or fourth picture only
  for (int i = 1; i < slow; i++) {
    R->encode(cb, n.view, n.weather, Quality(), (float)clock, cut);
    cut = false;
    [cb commit];
    [cb waitUntilCompleted];
    cb = [R->queue commandBuffer];
  }
  R->encode(cb, n.view, n.weather, Quality(), (float)clock, cut);
  cut = false;
  last = n;
  // feeling rays for the next picture, and the ears
  asked.clear();
  auto ray = [&](f3 o, f3 d, float most, uint mask = MASK_SOLID | MASK_GLASS) {
    asked.push_back({{o.x, o.y, o.z}, most, {d.x, d.y, d.z}, -1, 0, mask, 0, 0});
  };
  f3 e = n.view.eye;
  ray(e + v3(0, .2f, 0), v3(0, -1, 0), 9);
  for (float y : {-1.12f, -.05f})
    for (int i = 0; i < 8; i++) {
      float a = i * PI / 4;
      ray(e + v3(0, y, 0), v3(cosf(a), 0, sinf(a)), 2);
    }
  for (f3 d : {v3(1, 0, 0), v3(-1, 0, 0), v3(0, 1, 0), v3(0, -1, 0), v3(0, 0, 1), v3(0, 0, -1)}) ray(e, d, 200);
  if (w.pick.x >= 0) {
    pickNo++;
    f2 p = w.pick * 2 - 1;
    pickFrom = e;
    pickTo = norm(R->U.camZ + R->U.camX * p.x - R->U.camY * p.y);
    w.pick = v2(-1, -1);
    tag.on = false;
  }
  // asked with every picture until the answer is seen: pictures can end faster than they are read
  if (pickNo != pickSeen) {
    ray(pickFrom, pickTo, 2000);
    asked.back().ask = pickNo;
  }
  R->feel(cb, asked);
  {
    auto f = R->felt();
    if (pickNo != pickSeen && f.size() > 23 && f[23].ask == pickNo) {
      pickSeen = pickNo;
      const Feeler& a = f[23];
      f3 p = v3(a.o.x, a.o.y, a.o.z) + v3(a.d.x, a.d.y, a.d.z) * a.hit;
      describe(a.hit > 0 && !a.moves ? stoneAt(p, w.work) : ~0u, p);
    }
  }
  echo(cb);
  levels();
  id<CAMetalDrawable> d = [layer nextDrawable];
  if (d && (int)d.texture.width == R->width() && (int)d.texture.height == R->height()) {
    id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder];
    [b copyFromTexture:R->outTex() toTexture:d.texture];
    [b endEncoding];
    [cb presentDrawable:d];
  }
  dispatch_semaphore_t sem = flight;
  auto* g = &gpu;
  auto* ended = &gpuEnd;
  const int times = slow;
  [cb addCompletedHandler:^(id<MTLCommandBuffer> b) {
    *g = (float)((b.GPUEndTime - std::max(b.GPUStartTime, ended->load())) * 1e3 * times);
    *ended = b.GPUEndTime;
    dispatch_semaphore_signal(sem);
  }];
  [cb commit];
  if (!d) usleep(12000);
  if (std::lock_guard<std::mutex> g(m); peekInto) {
    [cb waitUntilCompleted];
    R->readPixels(*peekInto);
    peekW = R->width();
    peekH = R->height();
    peekInto = nullptr;
    peeked.notify_all();
  }
  choose();
  tell(n);
}
void Live::ripples() {  // the tones on their way through the church
  R->ripples.clear();
  Hall* h = sound.hall;
  for (int m = Hall::LOW; m <= Hall::HIGH; m++) {
    bool d = h->down(m);
    if (d && !pressed[m]) struck.push_back({clock, m});
    pressed[m] = d;
  }
  while (!struck.empty() && clock - struck.front().at > 6) struck.erase(struck.begin());
  if (w.panel != P_SOUND || !w.waves || w.work < 1.5f || w.taken) return;
  if (w.music) R->ripples = ripplesAt(h->songAt(), RIPPLE);
  for (const Struck& k : struck)
    R->ripples.push_back({(float)(clock - k.at) * RIPPLE + .06f, 1.5f, pitchOf(k.midi),
                          (uint32_t)(k.midi * 9000 + (int)(k.at * 60) * 13)});
  // many tones at once would hide the church: their light has a limit, as their sound has
  float all = 0;
  for (const auto& r : R->ripples) all += r.power * powf(std::max(0.f, 1 - r.run / 60), 1.5f);
  const float to = std::min(1.f, 1.7f / std::max(all, .01f));
  crowd += (to - crowd) * (to < crowd ? .35f : .04f);
  for (auto& r : R->ripples) r.power *= crowd;
}
void Live::choose() {
  // keeps the pace of the display. A change of the inner size costs one restless moment, so it waits for a clear
  // reason, but not after a cut, where nobody sees it. When stones fall, most of the time does not depend on this size,
  // and a coarser picture would gain nothing
  // the first pictures after a cut still tell the time of the old scene
  if (++seen > 4) gpuMean += (gpu - gpuMean) * std::max(.04f, 1.f / (seen - 4));
  for (int* n : {&wait, &rose, &barred})
    if (*n > 0) --*n;
  int to = step;
  auto would = [&](int k) {
    const float r = STEP[step].inner / STEP[k].inner, f = STEP[k].fresh / STEP[step].fresh;
    return gpuMean + slow * (.9f * R->pathTime * (r * r * (1 + 2 * coming) - 1) + R->renewTime * (f - 1));
  };
  // 60 pictures a second; but the steps for small chips show, and they are only for those who would not see 36
  auto most = [](int k) { return k + 1 < SMALL ? 17.5f : 27; };
  if (w.inner >= 0) {
    to = std::min(w.inner, STEPS - 1);
    w.inner = -1;
  } else if (seen > 16 && wait <= (gpuMean > 22 || coming > .5f ? 120 : 0)) {
    while (to < STEPS - 1 && would(to) > most(to) && would(to) - would(to + 1) > 1) to++;
    if (to == step)
      while (to > (barred ? finest : 0) && would(to - 1) < .83f * most(to - 1)) to--;
  }
  // the finer size was too slow after all: it must not come back again and again
  if (to == step) return;
  if (to < step) rose = 400;
  else if (rose) {
    finest = to;
    barred = 1800;
  }
  gpuMean = would(to);
  step = to;
  wait = 150;
  still();
  resize();
}
void Live::resize() {
  const Step& s = STEP[step];
  const int w = s.shown > 1 ? even(outW / s.shown) : outW, h = s.shown > 1 ? even(outH / s.shown) : outH;
  layer.drawableSize = CGSizeMake(w, h);
  R->fresh = s.fresh;
  R->hold(24, true);
  R->resize(std::min(w, even(outW / s.inner)), std::min(h, even(outH / s.inner)), w, h, true);
  cut = true;
}
// until no picture is on its way
void Live::still() {
  for (int i = 0; i < 2; i++) dispatch_semaphore_wait(flight, DISPATCH_TIME_FOREVER);
  for (int i = 0; i < 2; i++) dispatch_semaphore_signal(flight);
}
void Live::peek(std::vector<uint8_t>& bgra, int& W, int& H) {
  std::unique_lock<std::mutex> g(m);
  if (!R || !outW) return;
  peekInto = &bgra;
  peeked.wait(g, [&] { return !peekInto; });
  W = peekW;
  H = peekH;
}
void Live::tell(const Moment& n) {
  std::lock_guard<std::mutex> g(m);
  said.w = w;
  said.ready = true;
  said.gpu = gpuMean;
  said.held = R->dev.currentAllocatedSize / 1e9f;
  said.fps += (1 / std::max(dt, .001f) - said.fps) * .05f;
  said.inner = (int)(outH / STEP[step].inner);
  said.echo = t60;
  said.inside = inside > .5f;
  said.fall = fallSet;
  said.forces = netSet;
  said.fallLength = fallSet ? fall->length() : 0;
  const Film& F = w.reel ? theFall() : theFilm();
  said.length = F.length;
  said.shot = w.panel == P_FILM ? F.name(n.shot) : "";
  said.stones = (uint32_t)laidAt.size();
  said.laid =
      w.work > 1.5f ? said.stones : (uint32_t)(std::lower_bound(laidAt.begin(), laidAt.end(), w.work) - laidAt.begin());
  said.note = CACurrentMediaTime() - noteAt < 5 ? note : "";
  if (tag.on) {
    simd_float4 c = simd_mul(R->U.viewProj, simd_make_float4(tagAt, 1));
    tag.at = c.w > .05f ? v2(.5f + .5f * c.x / c.w, .5f - .5f * c.y / c.w) : v2(-9, -9);
  }
  said.tag = tag;
  if (w.taken || w.dark > .9f || (w.work < 1.5f && w.work < tagLaid)) tag.on = false;
}
bool Live::savePicture(const Moment& n, const std::string& path) {
  R->profile = false;
  R->fresh = 1;
  R->resize(3840, 2160, 3840, 2160, false);
  Quality q;
  q.accum = true;
  q.spp = 2;
  q.cacheRate = .5f;
  q.cacheN = 256;
  // who quits now gets the picture with more grain
  for (int i = 0; i < 60 && (i < 8 || !quit); i++) {
    @autoreleasepool {
      id<MTLCommandBuffer> cb = [R->queue commandBuffer];
      present(*R, scene, fallSet ? fall.get() : nullptr, cb, n, n, true);
      R->encode(cb, n.view, n.weather, q, (float)clock, i == 0);
      [cb commit];
      [cb waitUntilCompleted];
    }
  }
  return R->savePNG(path);
}
void Live::run() {
  @autoreleasepool {
    load();
  }
  before = CACurrentMediaTime();
  while (!quit) {
    @autoreleasepool {
      frame();
    }
  }
  if (R) {
    id<MTLCommandBuffer> cb = [R->queue commandBuffer];
    [cb commit];
    [cb waitUntilCompleted];
  }
  while (making > 0) usleep(2000);
}
