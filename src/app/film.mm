#include "cards.h"
#include "../render/mixer.h"
#include "../audio/audio.h"

static f3 hermite(f3 a, f3 b, f3 ta, f3 tb, float x) {
  float x2 = x * x, x3 = x2 * x;
  return a * (2 * x3 - 3 * x2 + 1) + ta * (x3 - 2 * x2 + x) + b * (3 * x2 - 2 * x3) + tb * (x3 - x2);
}
static void along(const std::vector<Key>& k, float u, View& v) {
  // smooth path through the keys, no stop at the ends of a shot
  size_t n = k.size();
  if (n == 1) {
    v.eye = k[0].eye;
    v.at = k[0].at;
    v.fov = k[0].fov;
    return;
  }
  size_t i = 0;
  while (i + 2 < n && u > k[i + 1].u) i++;
  const Key &a = k[i], &b = k[i + 1];
  float h = b.u - a.u, x = clampf((u - a.u) / h, 0, 1);
  auto slope = [&](size_t j, auto get) {
    if (j == 0) return (get(k[1]) - get(k[0])) / (k[1].u - k[0].u);
    if (j == n - 1) return (get(k[n - 1]) - get(k[n - 2])) / (k[n - 1].u - k[n - 2].u);
    return (get(k[j + 1]) - get(k[j - 1])) / (k[j + 1].u - k[j - 1].u);
  };
  auto eye = [](const Key& q) { return q.eye; };
  auto at = [](const Key& q) { return q.at; };
  auto fov = [](const Key& q) { return v3(q.fov, 0, 0); };
  v.eye = hermite(a.eye, b.eye, slope(i, eye) * h, slope(i + 1, eye) * h, x);
  v.at = hermite(a.at, b.at, slope(i, at) * h, slope(i + 1, at) * h, x);
  v.fov = hermite(v3(a.fov, 0, 0), v3(b.fov, 0, 0), slope(i, fov) * h, slope(i + 1, fov) * h, x).x;
}
static double bar(double b) { return (b - 1) * BAR; }
static float ramp(float a, float b, float x) { return smooth(a, b, x); }
static void say(Moment& m, const char* s, float u, float a, float b) {
  m.caption = s;
  m.said = ramp(a, a + .07f, u) * (1 - ramp(b, b + .07f, u));
}
static float dayRun(float u, float from, float hours) {
  // the hours go by, but the sun takes its time near the horizon, morning and evening
  auto cost = [](float h) {
    h = fmodf(h, 24);
    auto near = [h](float c) {
      float x = (h - c) / .9f;
      return expf(-x * x);
    };
    return 1 + 5 * (near(7.1f) + near(16.9f));
  };
  const int N = 960;
  float all = 0;
  for (int i = 0; i < N; i++) all += cost(from + hours * (i + .5f) / N);
  float left = u * all;
  for (int i = 0; i < N; i++) {
    float c = cost(from + hours * (i + .5f) / N);
    if (left < c) return from + hours * (i + left / c) / N;
    left -= c;
  }
  return from + hours;
}

const Film& theFilm() {
  static const Film F = {
      {
          {bar(1),
           "Before the first stone",
           {{0, v3(-138, 32, 44), v3(-57, 44, -39), 60},
            {.38f, v3(-139, 33.5f, 47), v3(-56.5f, 44, -37), 59.5f},
            {1, v3(-160, 46, 86), v3(-24, 9, -12), 50}},
           [](Moment& m, float u, double t) {
             // the title in the evening light; then the church leaves, stone by stone, and the place is empty at dusk
             const float s = (float)t, x = std::max(0.f, (s - 3.4f) / 7.6f);
             m.open = {20 - .45f * s - 120 * x * x, s};
             m.title = 1 - ramp(5.4f, 6.6f, s);
             m.work = m.title > 0 ? 2 : 0;
             m.weather.hour = 19.2f + 1.15f * ramp(2.5f, 13.3f, s);
             m.weather.cloud = .27f;
             m.weather.cloudTime = 3400 + 3 * s;
             m.weather.haze = .2f;
             m.weather.candles = 4;
             m.ev = mix(.25f, .10f, ramp(6, 13, s));
           }},
          {bar(5),
           "The choir rises",
           {{0, v3(104, 17, 58), v3(24, 9, 0), 46},
            {.5f, v3(111, 24, 6), v3(22, 15, 0), 46},
            {1, v3(98, 33, -52), v3(19, 21, 0), 46}},
           [](Moment& m, float u, double t) {
             m.weather.hour = 6.0f + 13.0f * u;
             m.weather.day = 130 + 60 * u;
             m.weather.cloud = .34f;
             m.weather.cloudTime = 300 + (float)t * 16;
             m.weather.haze = .2f;
           }},
          {bar(9),
           "Closing the vault",
           {{0, v3(-4.2f, 2.2f, 1.6f), v3(24, 9, -.4f), 72},
            {.45f, v3(1.5f, 2.4f, 1.3f), v3(22, 18, -.2f), 74},
            {1, v3(6.6f, 2.6f, .9f), v3(17, 33, 0), 78}},
           [](Moment& m, float u, double t) {
             m.weather.hour = 8.2f + 7.6f * u;
             m.weather.day = 200 + 30 * u;
             m.weather.cloud = .30f;
             m.weather.cloudTime = 900 + (float)t * 14;
             m.weather.season = .3f * u;
             m.flight = .009f;
             m.ev = .25f;
           }},
          {bar(13),
           "Seasons",
           {{0, v3(-52, 24, 104), v3(-8, 21, 0), 48},
            {.5f, v3(-120, 38, 84), v3(-16, 21, 0), 47},
            {1, v3(-156, 44, 24), v3(-26, 23, 0), 46}},
           [](Moment& m, float u, double t) {
             m.weather.hour = fmodf(dayRun(u, 7.6f, 47), 24);
             m.weather.day = 265 + 95 * u;
             m.weather.cloud = .40f + .15f * u;
             m.weather.cloudTime = 1500 + (float)t * 20;
             m.weather.season = 1;
             m.weather.snow = ramp(.42f, .62f, u) * .95f;
             m.weather.haze = .25f;
             m.weather.candles = .35f;
             m.flight = .010f;
             float dark = fabsf(m.weather.hour - 12) > 8 ? 1 : ramp(6.6f, 8.0f, fabsf(m.weather.hour - 12));
             m.adapt = .4f;
             m.neutral = mix(.42f, .10f, dark);
             m.ev = mix(-.15f, .10f, dark);
           }},
          {bar(16),
           "Inside the nave",
           {{0, v3(-8.5f, 2.1f, -1.6f), v3(-40, 12, 0), 74}, {1, v3(-19, 3.4f, -1.2f), v3(-52, 23, 0), 76}},
           [](Moment& m, float u, double t) {
             m.weather.hour = 8.0f + 9.0f * u;
             m.weather.day = 80 + 40 * u;
             m.weather.dust = 1 - .62f * u;
             m.weather.cloud = .28f;
             m.weather.cloudTime = 4000 + (float)t * 14;
             m.flight = .009f;
             m.neutral = .6f;
             m.ev = .3f;
           }},
          {bar(19),
           "The west front",
           {{0, v3(-131, 1.8f, 44), v3(-62, 27, 1), 66},
            {.5f, v3(-140, 16, 34), v3(-62, 34, 0), 64},
            {1, v3(-152, 34, 14), v3(-60, 37, 0), 62}},
           [](Moment& m, float u, double t) {
             m.weather.hour = 10.0f + 6.4f * u;
             m.weather.day = 150 + 20 * u;
             m.weather.cloud = .36f;
             m.weather.cloudTime = 5200 + (float)t * 15;
             m.flight = .010f;
           }},
          {bar(23),
           "Keystone",
           {{0, v3(-152, 34, 14), v3(-60, 37, 0), 62}, {1, v3(-171, 42, -34), v3(-44, 36, 0), 58}},
           [](Moment& m, float u, double t) {
             m.weather.hour = 16.4f + .9f * u;
             m.weather.day = 170;
             m.weather.cloud = .36f;
             m.weather.cloudTime = 5200 + (float)t * 15;
             m.flight = .010f;
           }},
          {bar(25),
           "Morning light",
           {{0, v3(-57, 2.0f, 2.2f), v3(-10, 13.5f, -1.0f), 70}, {1, v3(-38, 2.5f, 1.9f), v3(8, 15.5f, -.6f), 68}},
           [](Moment& m, float u, double t) {
             m.weather.hour = 10.2f + 1.0f * u;
             m.weather.day = 125;
             m.weather.cloud = .10f;
             m.weather.dust = 1.0f;
             m.neutral = .74f;
             m.ev = .40f;
           }},
          {bar(28),
           "The painted glass",
           {{0, v3(-37.4f, 3.2f, -9.0f), v3(-33.6f, 7.4f, -14.6f), 58},
            {1, v3(-31.0f, 6.6f, -8.6f), v3(-26.2f, 8.8f, -14.6f), 56}},
           [](Moment& m, float u, double t) {
             m.weather.hour = 11.0f;
             m.weather.day = 160;
             m.weather.cloud = .10f;
             m.weather.dust = .5f;
             m.neutral = .62f;
             m.ev = .05f;
             say(m, "123 windows, painted by code", u, .10f, .80f);
           }},
          {bar(30),
           "Colour crosses the floor",
           {{0, v3(-51.0f, 1.5f, 3.4f), v3(-39.0f, .9f, -4.6f), 56},
            {1, v3(-47.4f, 2.5f, 4.0f), v3(-37.0f, .8f, -4.8f), 56}},
           [](Moment& m, float u, double t) {
             m.weather.hour = 11.0f + 2.1f * u;
             m.weather.day = 172;
             m.weather.cloud = 0;
             m.weather.dust = 1.0f;
             m.neutral = .62f;
             m.ev = -.05f;
             say(m, "Traced sunlight takes the colours of the glass", u, .10f, .72f);
           }},
          {bar(32),
           "The crossing",
           {{0, v3(-1.6f, 1.6f, -3.0f), v3(.2f, 34, .8f), 80}, {1, v3(-1.0f, 9.5f, -2.0f), v3(.3f, 38, .4f), 74}},
           [](Moment& m, float u, double t) {
             m.weather.hour = 10.2f + .8f * u;
             m.weather.day = 160;
             m.weather.cloud = .1f;
             m.view.roll = -.55f + .75f * u;
             m.weather.dust = .55f;
             m.neutral = .7f;
             m.ev = .3f;
           }},
          {bar(34),
           "Night",
           {{0, v3(-122, 13, 74), v3(-34, 24, 0), 46}, {1, v3(-138, 16, 40), v3(-36, 26, 0), 46}},
           [](Moment& m, float u, double t) {
             m.weather.hour = 21.9f + .5f * u;
             m.weather.day = 300;
             m.weather.cloud = .30f;
             m.weather.cloudTime = 700 + (float)t * 4;
             m.weather.candles = 24;
             m.weather.haze = .3f;
             m.ev = -.70f;
           }},
          {bar(36),
           "Candle crowns",
           {{0, v3(-37.0f, 2.2f, 2.9f), v3(-22, 13, -.6f), 60}, {1, v3(-30.5f, 9.8f, 2.4f), v3(-12, 14.5f, -.8f), 58}},
           [](Moment& m, float u, double t) {
             m.weather.hour = 23;
             m.weather.day = 300;
             m.weather.candles = 1;
             m.weather.dust = .8f;
             m.neutral = .14f;
             m.ev = .05f;
             say(m, "Lit by 228 candles", u, .12f, .78f);
           }},
          {bar(38),
           "The organ",
           {{0, v3(-41.5f, 10.0f, 4.4f), v3(-60, 17.5f, -.4f), 58},
            {1, v3(-46.5f, 21.5f, -3.0f), v3(-60, 20.0f, .3f), 60}},
           [](Moment& m, float u, double t) {
             m.weather.hour = 23;
             m.weather.day = 300;
             m.weather.candles = 1.15f;
             m.weather.dust = .7f;
             m.neutral = .14f;
             m.ev = .05f;
             m.ripples = RIPPLE;
             say(m, "The sound of the organ, 18 times slower", u, .10f, .80f);
           }},
          {bar(40),
           "The choir at night",
           {{0, v3(7.6f, 2.6f, 1.6f), v3(27, 6.0f, 0), 62}, {1, v3(13.4f, 3.2f, 1.2f), v3(30, 6.2f, 0), 58}},
           [](Moment& m, float u, double t) {
             m.weather.hour = 23.5f;
             m.weather.day = 300;
             m.weather.candles = 1.1f;
             m.weather.dust = .9f;
             m.neutral = .16f;
             m.ev = .0f;
           }},
          {bar(42),
           "The evening sun",
           {{0, v3(-20, 2.0f, 1.8f), v3(-60, 16.5f, 0), 60}, {1, v3(-27, 2.8f, 1.4f), v3(-60, 19.5f, 0), 60}},
           [](Moment& m, float u, double t) {
             m.weather.hour = 17.1f + .55f * u;
             m.weather.day = 262;
             m.weather.cloud = 0;
             m.weather.dust = 1.4f;
             m.neutral = .66f;
             m.ev = .28f;
           }},
          {bar(44),
           "Flying buttresses",
           {{0, v3(66, 31, 37), v3(26, 27, 6), 52},
            {.5f, v3(44, 35, 46), v3(6, 29, 8), 54},
            {1, v3(10, 42, 53), v3(-24, 30, 6), 54}},
           [](Moment& m, float u, double t) {
             m.weather.hour = 16.3f + .4f * u;
             m.weather.day = 112;
             m.weather.cloud = .24f;
             m.weather.cloudTime = 2500 + (float)t * 3;
             m.ev = .1f;
             m.xray = ramp(.20f, .36f, u) * (1 - ramp(.84f, .96f, u));
             m.front = u < .56f ? 60 - 66 * ramp(.24f, .56f, u) : -100;
             m.rest = 1;
             say(m, "The weight of 83,982 tonnes on its way to the ground", u, .32f, .80f);
           }},
          {bar(47),
           "Evening over the hill",
           {{0, v3(-196, 52, -86), v3(-22, 34, 0), 42},
            {.5f, v3(-330, 96, -170), v3(-14, 30, 0), 40},
            {1, v3(-520, 168, -300), v3(-4, 26, 0), 38}},
           [](Moment& m, float u, double t) {
             m.weather.hour = 19.05f + .38f * u;
             m.weather.day = 170;
             m.weather.cloud = .18f;
             m.weather.cloudTime = 6100 + (float)t * 3;
             m.weather.candles = 2;
             m.weather.haze = .28f;
             m.ev = .08f;
             m.end = ramp(.62f, .74f, u) * (1 - ramp(.93f, .99f, u));
           }},
      },
      SONG - .3,
      0,
      3,
      [](Moment& m, double t) { m.work = t > bar(24.9) ? 2 : Mixer::workAt(t); }};
  return F;
}
// The fall. Time in the recording: the buttresses leave before 0; the vault opens after about six seconds
const Film& theFall() {
  auto day = [](Moment& m, float ev) {
    m.weather.hour = 10.2f;
    m.weather.day = 160;
    m.weather.cloud = .1f;
    m.neutral = .7f;
    m.ev = ev;
  };
  static const Film F = {
      {
          {0,
           "The buttresses leave",
           {{0, v3(-8, 33, 50), v3(-31, 25, 8), 50}, {1, v3(-13, 31.5f, 45), v3(-31, 25, 8), 50}},
           [](Moment& m, float u, double t) {
             m.weather.hour = 10.6f;
             m.weather.day = 160;
             m.weather.cloud = .2f;
             m.fall = -2.0f + (float)t * .55f;
             say(m, "Three bays lose their flying buttresses", u, .12f, .82f);
           }},
          {6,
           "The thrust of the vault",
           {{0, v3(-1.5f, 24.5f, 0), v3(-40, 21.5f, 0), 82}, {1, v3(-9.5f, 25.5f, 0), v3(-40, 22.5f, 0), 82}},
           [](Moment& m, float u, double t) {
             m.xray = 1;
             m.sliceX = -29.4f;
             m.sliceW = 1.7f;
             m.rest = .07f;
             m.fall = -.2f + (float)(t - 6) * .85f;
             say(m, "The thrust of the vault finds no support", u, .12f, .80f);
           }},
          {13,
           "The crown opens",
           {{0, v3(-48.5f, 2.2f, .3f), v3(-28, 31, 0), 66}, {1, v3(-47.5f, 2.2f, .3f), v3(-28, 24, 0), 70}},
           [day](Moment& m, float u, double t) {
             day(m, 0);
             m.fall = 6.0f + (float)(t - 13) * .40f;
           }},
          {20,
           "Stone and dust",
           {{0, v3(-3, 3.2f, -1.6f), v3(-32, 9, 0), 62}, {1, v3(-2, 3.6f, -1.6f), v3(-32, 8, 0), 60}},
           [day](Moment& m, float u, double t) {
             day(m, .25f);
             m.fall = 7.6f + (float)(t - 20) * .55f;
           }},
          {26,
           "Light",
           {{0, v3(-57.5f, 14.5f, 1.8f), v3(-26, 11, 0), 74}, {1, v3(-54.5f, 17, 1.4f), v3(-26, 15, 0), 74}},
           [day](Moment& m, float u, double t) {
             day(m, .25f);
             m.neutral = .45f;
             m.fall = 11.0f + (float)(t - 26) * .56f;
           }},
      },
      33,
      .8,
      1.5,
      nullptr};
  return F;
}
const Film& theDusk() {
  static const Film F = {{
                             {0,
                              "Winter dusk",
                              {{0, v3(-114, 25, 79), v3(-21, 21, 0), 46}, {1, v3(-120, 31, 58), v3(-23, 23, 0), 46}},
                              [](Moment& m, float u, double t) {
                                u = u * u * (3 - 2 * u);
                                const Key a = {0, v3(-114, 25, 79), v3(-21, 21, 0), 46},
                                          b = {1, v3(-122, 31, 56), v3(-24, 23, 0), 46};
                                m.view.eye = a.eye + (b.eye - a.eye) * u;
                                m.view.at = a.at + (b.at - a.at) * u;
                                m.weather.hour = 16.1f;
                                m.weather.day = 350;
                                m.weather.season = 1;
                                m.weather.snow = .95f;
                                m.weather.cloud = .45f;
                                m.weather.cloudTime = 2900 + 90 * u;
                                m.weather.candles = 6;
                                m.weather.haze = .2f;
                                m.work = .605f + .115f * u;
                                m.flight = .013f;
                              }},
                         },
                         10,
                         0,
                         0,
                         nullptr};
  return F;
}
float pitchOf(int midi) { return midi < 48 ? 0 : clampf((midi - 45) / 42.f, .3f, 1); }
std::vector<Renderer::Ripple> ripplesAt(double song, float speed) {
  struct Go {
    float t, pitch, power;
  };
  static const std::vector<Go> go = [] {
    std::vector<Tone> all;
    Song none;
    perform(none, &all);
    std::vector<Go> g;
    for (const Tone& q : all) {
      const bool low = q.midi < 48;
      float p = pitchOf((int)q.midi);
      bool same = false;
      for (size_t i = g.size(); i-- > 0 && q.t - g[i].t < .02f && !same;)
        if ((g[i].pitch == 0) == low) {
          g[i].pitch = std::max(g[i].pitch, p);
          g[i].power = std::max(g[i].power, low ? 1.6f : 1.f);
          same = true;
        }
      if (!same) g.push_back({q.t, p, low ? 1.6f : 1.f});
    }
    return g;
  }();
  std::vector<Renderer::Ripple> r;
  for (size_t i = 0; i < go.size(); i++) {
    float run = (float)(song - go[i].t) * speed;
    if (run > 0 && run < 95) r.push_back({run, go[i].power, go[i].pitch, (uint32_t)i * 9000});
  }
  return r;
}
Moment Film::at(double t) const {
  int k = 0;
  while (k + 1 < shots() && t >= shot[k + 1].t0) k++;
  Moment m;
  m.clock = t;
  m.shot = k;
  double a = shot[k].t0, b = start(k + 1);
  float u = (float)clampf((t - a) / (b - a), 0, 1);
  along(shot[k].path, u, m.view);
  if (all) all(m, t);
  shot[k].set(m, u, t);
  if (t < fadeIn) m.fade = (float)smooth(0, (float)fadeIn, (float)t);
  double left = length - t;
  if (left < fadeOut) m.fade = std::min(m.fade, (float)smooth(0, (float)fadeOut, (float)left));
  return m;
}
void foresee(Renderer& R, const Film& F, const Moment& now) {
  const double T = F.start(now.shot + 1);
  if (now.shot + 1 >= F.shots() || T - now.clock > 4) return;
  const Moment next = F.at(T);
  if (now.work >= 1 && next.work >= 1 && now.fall < -900 && next.fall < -900)
    R.expect(next.shot, next.view, next.weather, next.ev);
}
// who jumps into the middle of a scene meets another hour
void meet(Renderer& R, const Film& F, const Moment& now) {
  const bool start = now.clock < F.start(now.shot) + .3;
  R.hold(R.arrive(start ? now.shot : -2) ? 5 : 16, false);
}
void present(Renderer& R, const Scene& s, Fall* fall, id<MTLCommandBuffer> cb, const Moment& n, const Moment& p,
             bool live) {
  R.stand = Stand();
  R.partFree = R.dusty = false;
  if (n.open.front < 900) openAt(s, *R.order, n.open, p.open, live, R.stand);
  else if (n.work < 1.5f) standAt(s, *R.order, n.work, n.flight, p.work, p.flight, R.stand);
  if (n.title > 0) layTitle(R);
  R.words = n.title;
  R.exposureBias = n.ev;
  R.neutral = n.neutral;
  R.adapt = n.adapt;
  R.rippleSrc = v3(-60.5f, 19, .6f);
  if (n.ripples > 0) R.ripples = ripplesAt(n.clock, n.ripples);
  else if (!live) R.ripples.clear();
  R.post.fade = n.fade;
  R.xray = n.xray;
  R.lineFront = n.front;
  R.lineGain = n.gain;
  R.sliceX = n.sliceX;
  R.sliceW = n.sliceW;
  R.sliceRest = n.rest;
  if (n.fall > -900 && fall) {
    float before = p.fall > -900 && p.fall <= n.fall ? p.fall : n.fall;
    fall->show(R, n.fall, before, n.xray > 0);
    if (n.xray < 1 && n.fall > 0) {
      if (live) fall->follow(R, cb, n.fall);
      else if (n.fall - fall->air() > .06f || n.fall < fall->air() - 1e-4f || !R.dust) fall->settle(R, n.fall);
      else fall->stir(R, cb, fall->air(), n.fall);
      R.dusty = true;
    }
  }
}
