#include "mixer.h"
#include <dispatch/dispatch.h>

float Mixer::workAt(double t) { return (float)clampf((t - 12.0) / (74.0 - 12.0), 0, 1); }
void Mixer::render(const Song& song, Wave& L, Wave& Rr) {
  size_t n = song.organ.size();
  L.assign(n, 0);
  Rr.assign(n, 0);
  struct Room {
    double t;
    float T;
    Impulse organ, north, south, bells, work;
  };
  std::vector<Room> rooms;
  for (double t : {0.0, 18.0, 25.0, 32.0, 39.0, 46.0, 53.0, 60.0, 68.0, 76.0})
    rooms.push_back({t, workAt(t), {}, {}, {}, {}, {}});
  const f3 ear = v3(-6.5f, 1.7f, 1.1f), look = v3(1, 0, 0), organ = v3(-60.5f, 19, .6f);
  std::vector<std::array<Echo, 5>> E(rooms.size());
  for (size_t i = 0; i < rooms.size(); i++) {
    float T = rooms[i].T;
    R.stand = Stand();
    if (T < 1) standAt(S, *R.order, T, .001f, T, .001f, R.stand);
    E[i][0] = R.hear(organ, v3(1, 0, 0), .55f, ear, look, 65536);
    E[i][1] = R.hear(v3(15, 1.8f, -5.0f), v3(0, 0, 1), .5f, ear, look, 65536);
    E[i][2] = R.hear(v3(17, 1.8f, 5.0f), v3(0, 0, -1), .5f, ear, look, 65536);
    E[i][3] = R.hear(v3(-65, 64, 12), v3(0, -1, 0), 0, ear, look, 32768);
    E[i][4] = R.hear(v3(T < .4f ? 22 : -34, 6, -3), v3(0, 1, 0), 0, ear, look, 32768);
  }
  auto* rp = rooms.data();
  auto* ep = E.data();
  size_t N = rooms.size();
  dispatch_apply(N * 5, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t j) {
    Room& r = rp[j / 5];
    Impulse h = makeImpulse(ep[j / 5][j % 5], (uint32_t)(j % 5 + 1));
    (j % 5 == 0 ? r.organ : j % 5 == 1 ? r.north : j % 5 == 2 ? r.south : j % 5 == 3 ? r.bells : r.work) = std::move(h);
  });
  for (auto& r : rooms) {
    char b[200];
    snprintf(b, sizeof b, "work %3.0f %%: the organ would ring for %.1f s, the choir for %.1f s, clarity %+.1f dB",
             r.T * 100, r.organ.t60, r.north.t60, r.north.clarity);
    log.push_back(b);
  }
  auto window = [rp, N](size_t i) {
    return [rp, N, i](double t) {
      double a = i ? rp[i - 1].t : -1, m = rp[i].t, c = i + 1 < N ? rp[i + 1].t : 1e9;
      if (t <= a || t >= c) return 0.f;
      double x = t < m ? (t - a) / (m - a) : i + 1 < N ? (c - t) / (c - m) : 1;
      return (float)sin(1.5707963 * x);
    };
  };
  // Each group on its own pair of tracks first
  // organ, choir, bells, work
  std::vector<Wave> track(8, Wave(n, 0.f));
  Wave* tk = track.data();
  const Song* sp = &song;
  dispatch_apply(N * 5, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t j) {
    size_t i = j / 5;
    Room& r = rp[i];
    size_t a = (size_t)((i ? rp[i - 1].t : 0) * SR), b = i + 1 < N ? (size_t)(rp[i + 1].t * SR) : n;
    auto w = window(i);
    switch (j % 5) {
      case 0: convolve(sp->organ, r.organ, a, b, w, 1, tk[0], tk[1]); break;
      case 1: convolve(sp->choirN, r.north, a, b, w, 1, tk[2], tk[3]); break;
      case 2: convolve(sp->choirS, r.south, a, b, w, 1, tk[2], tk[3]); break;
      case 3: convolve(sp->bells, r.bells, a, b, w, 1, tk[4], tk[5]); break;
      default: convolve(sp->work, r.work, a, b, w, 1, tk[6], tk[7]);
    }
  });
  // Then the balance: every group is brought to its level in every section, with slow fades between them
  struct Sec {
    double a, b;
    float organ, choir;
  };
  static const Sec SEC[] = {{1, 5, -60, -25},         {5, 9, -60, -21.5f},      {9, 13, -25, -19.5f},
                            {13, 16, -22.5f, -18.5f}, {16, 19, -20, -17.5f},    {19, 23, -16, -15},
                            {23, 24.6, -15, -15},     {24.6, 34, -28, -20.5f},  {34, 36, -20.5f, -60},
                            {36, 38, -18, -60},       {38, 42, -15.5f, -17.5f}, {42, 47, -14.5f, -15},
                            {47, 60, -14, -15}};
  const int M = sizeof SEC / sizeof *SEC;
  auto rms = [&](int g, double t0, double t1) {
    size_t a = (size_t)(t0 * SR), b = std::min(n, (size_t)(t1 * SR));
    double e = 0;
    for (size_t i = a; i < b; i++) e += track[g][i] * track[g][i] + track[g + 1][i] * track[g + 1][i];
    return (float)(10 * log10(e / (2.0 * std::max<size_t>(1, b - a)) + 1e-20));
  };
  std::vector<float> gain(M * 2);
  for (int k = 0; k < M; k++) {
    double t0 = (SEC[k].a - 1) * BAR, t1 = (std::min(SEC[k].b, 49.0) - 1) * BAR;
    float o = rms(0, t0, t1), c = rms(2, t0, t1);
    gain[k * 2] = o < -90 ? 0 : SEC[k].organ - o;
    gain[k * 2 + 1] = c < -90 ? 0 : SEC[k].choir - c;
    char b[160];
    snprintf(b, sizeof b, "bars %2.0f-%2.0f: organ %+.1f dB, choir %+.1f dB", SEC[k].a, SEC[k].b, gain[k * 2],
             gain[k * 2 + 1]);
    log.push_back(b);
  }
  for (int g = 0; g < 2; g++)
    for (int k = 0; k < M; k++) {
      bool silent = (g ? SEC[k].choir : SEC[k].organ) < -50;
      if (silent) gain[k * 2 + g] = k + 1 < M && k == 0 ? 0 : gain[(k ? k - 1 : 0) * 2 + g];
    }
  for (int g = 0; g < 2; g++)
    for (int k = M - 2; k >= 0; k--)
      if ((g ? SEC[k].choir : SEC[k].organ) < -50) gain[k * 2 + g] = gain[(k + 1) * 2 + g];
  auto ride = [&](int g, double t) {
    const double F = .9;
    for (int k = 0; k + 1 < M; k++) {
      double e = (SEC[k].b - 1) * BAR;
      if (t < e - F) return gain[k * 2 + g];
      if (t < e + F) return mix(gain[k * 2 + g], gain[(k + 1) * 2 + g], smooth(-F, F, t - e));
    }
    return gain[(M - 1) * 2 + g];
  };
  float bells = powf(10, (-21 - rms(4, 150, 164)) / 20), work = powf(10, (-31 - rms(6, 20, 60)) / 20), go = 0, gc = 0,
        fade = 0;
  for (size_t i = 0; i < n; i++) {
    double t = i / (double)SR;
    if (i % 64 == 0) {
      go = powf(10, ride(0, t) / 20);
      gc = powf(10, ride(1, t) / 20);
      fade = (float)clampf((n / (float)SR - t) / 4.5f, 0, 1);
    }
    for (int e = 0; e < 2; e++) {
      float v = track[e][i] * go + track[2 + e][i] * gc + track[4 + e][i] * bells + track[6 + e][i] * work +
                (e ? song.airR : song.airL)[i] * .5f;
      (e ? Rr : L)[i] = v * fade;
    }
  }
  // Master: a little less below 70 Hz, then a limiter that looks 6 ms ahead
  {
    float lo[2] = {};
    const float c = 1 - expf(-6.2832f * 70 / SR);
    for (size_t i = 0; i < n; i++)
      for (int e = 0; e < 2; e++) {
        float& v = (e ? Rr : L)[i];
        lo[e] += c * (v - lo[e]);
        v -= .30f * lo[e];
      }
  }
  {
    const int A = 288;
    const float TOP = .89f, rel = expf(-1.f / (.22f * SR));
    std::vector<float> want(n, 1);
    for (size_t i = 0; i < n; i++) {
      float p = std::max(fabsf(L[i]), fabsf(Rr[i]));
      want[i] = p > TOP ? TOP / p : 1;
    }
    float g = 1;
    std::vector<float> G(n);
    for (size_t i = 0; i < n; i++) {
      g = std::min(want[i], 1 - (1 - g) * rel);
      G[i] = g;
    }
    for (size_t i = n - 1; i-- > 0;) {
      float t = G[i + 1] + (1.f - G[i + 1]) / A * .9f;
      G[i] = std::min(G[i], std::min(1.f, t));
    }
    float deepest = 1;
    for (size_t i = 0; i < n; i++) {
      L[i] *= G[i];
      Rr[i] *= G[i];
      deepest = std::min(deepest, G[i]);
    }
    char b[80];
    snprintf(b, sizeof b, "limiter: at most %.1f dB", 20 * log10f(deepest));
    log.push_back(b);
  }
}
