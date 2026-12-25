#include "audio.h"
#include <Accelerate/Accelerate.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <mutex>

static const float CENTRE[8] = {63, 125, 250, 500, 1000, 2000, 4000, 8000};
struct RNG {
  uint64_t s;
  float n() {
    auto u = [&] {
      s ^= s << 13;
      s ^= s >> 7;
      s ^= s << 17;
      return (s >> 11) * (1.0 / 9007199254740992.0);
    };
    double a = u(), b = u();
    return (float)(sqrt(-2 * log(a + 1e-300)) * cos(6.283185307179586 * b));
  }
};
struct FFT {  // real transform of 2^k points
  vDSP_Length k;
  size_t n;
  FFTSetup s;
  explicit FFT(int k_) : k(k_), n(1ull << k_), s(vDSP_create_fftsetup(k_, kFFTRadix2)) {}
  ~FFT() { vDSP_destroy_fftsetup(s); }
  void fwd(const float* x, DSPSplitComplex& y) const {
    vDSP_ctoz((const DSPComplex*)x, 2, &y, 1, n / 2);
    vDSP_fft_zrip(s, &y, 1, k, FFT_FORWARD);
  }
  void inv(DSPSplitComplex& y, float* x) const {
    vDSP_fft_zrip(s, &y, 1, k, FFT_INVERSE);
    vDSP_ztoc(&y, 1, (DSPComplex*)x, 2, n / 2);
    float g = 1.0f / (2 * n);
    vDSP_vsmul(x, 1, &g, x, 1, n);
  }
};
struct Split {
  Wave r, i;
  DSPSplitComplex c;
  explicit Split(size_t n) : r(n), i(n) { c = {r.data(), i.data()}; }
};

// The rays give energy over time in eight bands. Noise with exactly that energy is what the ear hears as the room; the
// first echoes keep their places.
Impulse makeImpulse(const Echo& E, uint32_t seed) {
  Impulse h;
  const int B = E.bands;
  std::vector<double> tail(B, 0);
  int last = 0;
  double all = 0;
  for (float x : E.e) all += x;
  {
    double run = 0;
    for (int t = 0; t < E.bins; t++) {
      for (int b = 0; b < B * 2; b++) run += E.e[t * B * 2 + b];
      if (run < all * (1 - 1e-7)) last = t;
    }
  }
  last = std::min(E.bins - 1, last + 60);
  size_t len = (size_t)((last + 1) * .001 * SR) + 2048;
  int k = 1;
  while ((1ull << k) < len) k++;
  k = std::max(k, 12);
  FFT f(k);
  size_t n = f.n;
  h.l.assign(n, 0);
  h.r.assign(n, 0);
  Wave base[2], x(n), side(n);
  RNG r{seed * 2654435761ull + 88172645463325252ull};
  for (auto& w : base) {
    w.resize(n);
    for (float& v : w) v = r.n();
  }
  Split S0(n / 2), S1(n / 2), S(n / 2);
  f.fwd(base[0].data(), S0.c);
  f.fwd(base[1].data(), S1.c);
  for (int b = 0; b < B; b++)
    for (int ear = 0; ear < 2; ear++) {
      // below 160 Hz both ears hear the same
      double pow_ = 0;
      for (size_t q = 0; q < n / 2; q++) {
        float hz = (float)q * SR / n, o = log2f(std::max(hz, 1.f) / CENTRE[b]), g = 0;
        if (b == 0 && o < 0) g = hz > 28 ? 1 : 0;
        else if (b == B - 1 && o > 0) g = o < .75f ? 1 : 0;
        else if (fabsf(o) < 1) g = cosf(fabsf(o) * 1.5707963f);
        float mixf = std::clamp(log2f(std::max(hz, 1.f) / 160) / 2.2f, 0.f, 1.f), other = ear ? sqrtf(mixf) : 0,
              own = sqrtf(1 - other * other);
        S.r[q] = g * (own * S0.r[q] + other * S1.r[q]);
        S.i[q] = g * (own * S0.i[q] + other * S1.i[q]);
        pow_ += g * g;
      }
      S.r[0] = S.i[0] = 0;
      f.inv(S.c, x.data());
      float unit = (float)(1 / sqrt(pow_ / (n / 2) + 1e-20));
      Wave& out = ear ? h.r : h.l;
      auto e = [&](int t) {
        t = std::clamp(t, 0, E.bins - 1);
        return (double)E.e[(t * B + b) * 2 + ear];
      };
      std::vector<float> env(last + 2);
      for (int t = 0; t <= last + 1; t++) {
        int w = t < 80 ? 0 : t < 300 ? 2 : t < 1500 ? 8 : 25;
        double s = 0;
        for (int q = -w; q <= w; q++) s += e(t + q);
        env[t] = (float)sqrt(s / (2 * w + 1) / (SR * .001));
      }
      for (size_t i = 0; i < n; i++) {
        double t = i * 1000.0 / SR;
        int q = (int)t;
        if (q > last) break;
        float w = (float)(t - q);
        out[i] += unit * x[i] * (env[q] * (1 - w) + env[q + 1] * w);
      }
    }
  if (E.direct) {
    size_t at = (size_t)(E.dist / 343 * SR);
    float g = (float)(1 / sqrt(4 * M_PI)) / std::max(1.f, E.dist) * 1.0f;
    if (at + 40 < n) {
      int itd = (int)(E.side * 28);
      h.l[at + std::max(0, itd)] += g * (1 - .25f * E.side);
      h.r[at + std::max(0, -itd)] += g * (1 + .25f * E.side);
    }
  }
  // decay: time for 60 dB from the slope between -5 and -35 dB at 500 Hz and 1 kHz
  {
    std::vector<double> sch(E.bins + 1, 0);
    for (int t = E.bins - 1; t >= 0; t--) {
      double s = 0;
      for (int b = 3; b <= 4; b++) s += E.e[(t * B + b) * 2] + E.e[(t * B + b) * 2 + 1];
      sch[t] = sch[t + 1] + s;
    }
    int a = 0, c = 0;
    for (int t = 0; t < E.bins; t++) {
      double d = 10 * log10(sch[t] / (sch[0] + 1e-30) + 1e-30);
      if (d > -5) a = t;
      if (d > -35) c = t;
    }
    h.t60 = (c - a) * .001f * 2;
    int first = 0;
    while (first < E.bins && sch[first] > sch[0] * .9999999) first++;
    double early = sch[0] - sch[std::min(E.bins, first + 80)];
    h.clarity = (float)(10 * log10((early + 1e-30) / (sch[std::min(E.bins, first + 80)] + 1e-30)));
  }
  return h;
}
void convolve(const Wave& dry, const Impulse& h, size_t from, size_t to, const std::function<float(double)>& window,
              float gain, Wave& L, Wave& R) {
  to = std::min(to, dry.size());
  if (from >= to) return;
  const int k = 21;
  static FFT f(k);
  static std::mutex m;
  size_t n = f.n, hl = std::min(h.l.size(), n / 2), step = n - hl;
  Wave a(n);
  Split Hl(n / 2), Hr(n / 2), X(n / 2), Y(n / 2);
  std::copy(h.l.begin(), h.l.begin() + hl, a.begin());
  f.fwd(a.data(), Hl.c);
  std::fill(a.begin(), a.end(), 0);
  std::copy(h.r.begin(), h.r.begin() + hl, a.begin());
  f.fwd(a.data(), Hr.c);
  for (size_t at = from; at < to; at += step) {
    std::fill(a.begin(), a.end(), 0);
    bool any = false;
    for (size_t i = 0; i < step && at + i < to; i++) {
      float v = dry[at + i];
      if (v != 0) {
        a[i] = v * window((at + i) / (double)SR) * gain;
        any = true;
      }
    }
    if (!any) continue;
    f.fwd(a.data(), X.c);
    for (int ear = 0; ear < 2; ear++) {
      Split& H = ear ? Hr : Hl;
      Y.r[0] = X.r[0] * H.r[0];
      Y.i[0] = X.i[0] * H.i[0];
      DSPSplitComplex x1 = {X.r.data() + 1, X.i.data() + 1}, h1 = {H.r.data() + 1, H.i.data() + 1},
                      y1 = {Y.r.data() + 1, Y.i.data() + 1};
      vDSP_zvmul(&x1, 1, &h1, 1, &y1, 1, n / 2 - 1, 1);
      Wave o(n);
      f.inv(Y.c, o.data());
      std::lock_guard<std::mutex> g(m);
      Wave& out = ear ? R : L;
      float half = .5f;
      size_t cnt = std::min(n, out.size() > at ? out.size() - at : 0);
      vDSP_vsma(o.data(), 1, &half, out.data() + at, 1, out.data() + at, 1, cnt);
    }
  }
}

// ---------------------------------------------------------------- live
struct LiveRoom::Impl {
  // parts x (l re, l im, r re, r im) x 512
  static const int K = 10, N = 1024, H = 512;
  FFT f{K};
  struct Room {
    int parts = 0;
    std::vector<float> d;
  };
  struct Source {
    std::vector<float> past;
    Wave hist = Wave(N, 0.f);
    std::shared_ptr<Room> now, next, old;
  };
  std::vector<Source> s;
  int at = 0;
  static const int MAX = 1100;
  std::mutex m;
  float limit = 1;
};
LiveRoom::LiveRoom(int n) : p(new Impl) {
  p->s.resize(n);
  for (auto& q : p->s) q.past.assign((size_t)Impl::MAX * 2 * Impl::H, 0);
}
LiveRoom::~LiveRoom() = default;
void LiveRoom::set(int k, const Impulse& h) {
  auto r = std::make_shared<Impl::Room>();
  r->parts = std::min<int>(Impl::MAX, (int)((h.l.size() + B - 1) / B));
  r->d.assign((size_t)r->parts * 4 * Impl::H, 0);
  Wave a(Impl::N);
  for (int i = 0; i < r->parts; i++)
    for (int e = 0; e < 2; e++) {
      const Wave& w = e ? h.r : h.l;
      std::fill(a.begin(), a.end(), 0);
      size_t o = (size_t)i * B, c = o < w.size() ? std::min<size_t>(B, w.size() - o) : 0;
      std::copy(w.begin() + o, w.begin() + o + c, a.begin());
      float* d = r->d.data() + (size_t)i * 4 * Impl::H + e * 2 * Impl::H;
      DSPSplitComplex c2 = {d, d + Impl::H};
      p->f.fwd(a.data(), c2);
    }
  while (r->parts > 1) {
    float mx = 0;
    vDSP_maxmgv(r->d.data() + (size_t)(r->parts - 1) * 4 * Impl::H, 1, &mx, 4 * Impl::H);
    if (mx > 1e-6f) break;
    r->parts--;
  }
  // large memory is given back here, never on the audio thread
  std::shared_ptr<Impl::Room> gone[2];
  std::lock_guard<std::mutex> g(p->m);
  gone[0] = std::move(p->s[k].old);
  gone[1] = std::move(p->s[k].next);
  p->s[k].next = r;
}
void LiveRoom::run(const float* const* in, float* L, float* R) {
  const int H = Impl::H, N = Impl::N;
  std::fill(L, L + B, 0.f);
  std::fill(R, R + B, 0.f);
  float yr[H], yi[H], o[N];
  p->at = (p->at + Impl::MAX - 1) % Impl::MAX;
  for (size_t k = 0; k < p->s.size(); k++) {
    Impl::Source& s = p->s[k];
    std::copy(s.hist.begin() + B, s.hist.end(), s.hist.begin());
    std::copy(in[k], in[k] + B, s.hist.begin() + B);
    float* x = s.past.data() + (size_t)p->at * 2 * H;
    DSPSplitComplex X = {x, x + H};
    p->f.fwd(s.hist.data(), X);
    std::shared_ptr<Impl::Room> fresh;
    if (p->m.try_lock()) {
      if (s.next && !s.old) {
        fresh = std::move(s.next);
        s.old = s.now;
      }
      p->m.unlock();
    }
    auto play = [&](const Impl::Room& r, float a, float b) {
      for (int e = 0; e < 2; e++) {
        std::fill(yr, yr + H, 0.f);
        std::fill(yi, yi + H, 0.f);
        float dc = 0, ny = 0;
        DSPSplitComplex Y = {yr, yi};
        for (int i = 0; i < r.parts; i++) {
          float* q = s.past.data() + (size_t)((p->at + i) % Impl::MAX) * 2 * H;
          const float* d = r.d.data() + (size_t)i * 4 * H + e * 2 * H;
          DSPSplitComplex A = {q, q + H}, D = {(float*)d, (float*)d + H};
          dc += q[0] * d[0];
          ny += q[H] * d[H];
          vDSP_zvma(&A, 1, &D, 1, &Y, 1, &Y, 1, H);
        }
        yr[0] = dc;
        yi[0] = ny;
        p->f.inv(Y, o);
        float* out = e ? R : L;
        for (int i = 0; i < B; i++) out[i] += .5f * o[N - B + i] * (a + (b - a) * i / B);
      }
    };
    if (fresh) {
      if (s.now) play(*s.now, 1, 0);
      play(*fresh, 0, 1);
      s.now = fresh;
    } else if (s.now) play(*s.now, 1, 1);
  }
}
bool writeWav(const std::string& path, const Wave& l, const Wave& r) {
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) return false;
  uint32_t n = (uint32_t)std::min(l.size(), r.size()), bytes = n * 6;
  auto w32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
  auto w16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
  fwrite("RIFF", 4, 1, f);
  w32(36 + bytes);
  fwrite("WAVEfmt ", 8, 1, f);
  w32(16);
  w16(1);
  w16(2);
  w32(SR);
  w32(SR * 6);
  w16(6);
  w16(24);
  fwrite("data", 4, 1, f);
  w32(bytes);
  std::vector<uint8_t> o(bytes);
  for (uint32_t i = 0; i < n; i++)
    for (int e = 0; e < 2; e++) {
      int v = (int)lroundf(std::clamp((e ? r : l)[i], -1.f, 1.f) * 8388607);
      uint8_t* q = &o[i * 6 + e * 3];
      q[0] = v;
      q[1] = v >> 8;
      q[2] = v >> 16;
    }
  fwrite(o.data(), 1, bytes, f);
  fclose(f);
  return true;
}
