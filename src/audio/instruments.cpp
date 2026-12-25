#include "audio.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>

static const float TAU = 6.28318530718f;
static inline uint32_t h32(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return x;
}
struct Rand {
  uint32_t s;
  float u() {
    s = h32(s + 0x9e3779b9u);
    return (s >> 8) / 16777216.0f;
  }
  float n() { return u() + u() + u() - 1.5f; }
};
static inline float db(float x) { return powf(10, x / 20); }
static inline float hzOf(float midi) { return 440 * powf(2, (midi - 69) / 12); }
static inline float ease(float x) {
  x = std::clamp(x, 0.f, 1.f);
  return x * x * (3 - 2 * x);
}

// ---------------------------------------------------------------- organ pipes
// Levels of the harmonics in dB. A stopped pipe has almost no even harmonics, a reed has many, a string has a weak
// fundamental.
static float level(int stop, int k, float hz) {
  float x = 0;
  switch (stop) {
    case PRINCIPAL8:
    case OCTAVE4:
    case SUPER2:
    case PRINCIPAL16:
    case MIXTURE: {
      static const float P[] = {0, -5, -10, -15, -20, -24, -29, -33, -38, -42, -46, -50};
      x = k <= 12 ? P[k - 1] : -50 - 3.f * (k - 12);
      break;
    }
    case BOURDON8:
    case BOURDON16:
    case CONTRA32: {
      static const float P[] = {0, -36, -13, -42, -27, -48, -36, -54, -46};
      x = k <= 9 ? P[k - 1] : -90;
      break;
    }
    case FLUTE4: {
      static const float P[] = {0, -15, -27, -38, -48};
      x = k <= 5 ? P[k - 1] : -90;
      break;
    }
    case GAMBA8:
    case CELESTE8: {
      static const float P[] = {-5, -2, -3, -6, -9, -12, -15, -18, -21, -24, -27, -30, -33, -36, -39, -42};
      x = k <= 16 ? P[k - 1] : -90;
      break;
    }
    case TRUMPET8:
    case CLARION4:
    case BOMBARDE16: {
      float f = hz * k;
      x = -1.35f * (k - 1) + 5.5f * expf(-powf(log2f(f / 1150), 2) / 1.1f) + (k == 1 ? -3 : 0);
      if (k & 1) x += .8f;
      break;
    }
  }
  // the pipe scale rolls off
  float f = hz * k;
  x -= 6 * std::max(0.f, log2f(f / 3800));
  return x;
}
static const float FOOT[STOPS] = {.5f, 1, 2, 1, 2, 4, 4, 1, 1, 1, 2, .5f, .25f, .5f};
const Pipe& pipe(int stop, int midi) {
  // the pipes stay until the very end, because the audio thread still plays while the program ends
  static auto& all = *new std::map<int, std::unique_ptr<Pipe>>;
  static auto& m = *new std::mutex;
  std::lock_guard<std::mutex> guard(m);
  auto& p = all[stop * 256 + midi];
  if (p) return *p;
  p.reset(new Pipe);
  Rand r{(uint32_t)(stop * 7919 + midi * 104729 + 3)};
  float hz = hzOf(midi) * FOOT[stop];
  hz *= powf(2, (r.n() * 1.6f + (stop == CELESTE8 ? 7.f : 0)) / 1200);
  p->hz = hz;
  p->cycle.assign(2049, 0);
  int kmax = std::min(48, (int)(11000 / hz));
  for (int k = 1; k <= std::max(1, kmax); k++) {
    float a = db(level(stop, k, hz) + r.n() * 2.2f), ph = r.u() * TAU;
    if (a < 1e-4f) continue;
    for (int i = 0; i <= 2048; i++) p->cycle[i] += a * sinf(TAU * k * i / 2048 + ph);
  }
  if (stop == MIXTURE) {  // four ranks that break back towards the treble: 2', 1 1/3', 1', 2/3'
    std::fill(p->cycle.begin(), p->cycle.end(), 0);
    float base = hzOf(midi);
    static const int H[] = {4, 6, 8, 12};
    p->hz = base;
    for (int h : H) {
      int q = h;
      while (base * q > 5200) q /= 2;
      for (int k = 1; k <= 6 && base * q * k < 12000; k++) {
        float a = db(level(PRINCIPAL8, k, base * q)) * .55f, ph = r.u() * TAU;
        for (int i = 0; i <= 2048; i++) p->cycle[i] += a * sinf(TAU * k * q * i / 2048 + ph);
      }
    }
  }
  bool reed = stop == TRUMPET8 || stop == CLARION4 || stop == BOMBARDE16;
  float e = 0;
  for (float x : p->cycle) e += x * x;
  e = sqrtf(e / 2048);
  static const float VOL[STOPS] = {1.0f, .80f, .42f, .85f, .52f, .34f, .50f, .52f, .46f, .95f, .55f, 1.0f, 1.15f, 1.0f};
  float g = VOL[stop] / e * powf(130 / std::max(hz, 40.f), .22f) * (1 + .06f * r.n());
  for (float& x : p->cycle) x *= g;
  p->attack = (reed ? .030f : .042f) * powf(260 / hz, .38f) + .012f;
  p->attack = std::clamp(p->attack, .014f, .22f);
  p->release = .05f + 14 / hz;
  p->chiff = reed ? .03f : (stop == BOURDON8 || stop == FLUTE4 ? .22f : .12f);
  p->noise = .008f;
  return *p;
}
void addPipe(Wave& out, int stop, int midi, double t, double d, float gain, uint32_t seed) {
  const Pipe& p = pipe(stop, midi);
  Rand r{h32(seed * 31 + stop * 1009 + midi)};
  t += .004 + r.u() * .006;
  size_t a = (size_t)std::max(0.0, t * SR), n = (size_t)((d + p.release * 5) * SR);
  double ph = r.u() * 2048;
  float hold = (float)d, w1 = 0, w2 = 0, drift = r.u() * TAU,
        bp = std::min(.95f, 2 * sinf(TAU / 2 * std::min(p.hz * 2.6f, 9000.f) / SR));
  const float* c = p.cycle.data();
  for (size_t i = 0; i < n && a + i < out.size(); i++) {
    float s = i / (float)SR, on = 1 - expf(-s / p.attack * 2.6f), off = s > hold ? expf(-(s - hold) / p.release) : 1;
    double inc = p.hz * 2048 / SR *
                 (1 + .00035f * sinf(TAU * 1.7f * s + drift) - .012f * expf(-s / (p.attack * .6f)) -
                  (s > hold ? .006f * (1 - off) : 0));
    ph += inc;
    if (ph >= 2048) ph -= 2048;
    int k = (int)ph;
    float f = (float)(ph - k), v = c[k] + (c[k + 1] - c[k]) * f;
    float x = r.u() * 2 - 1;
    w1 += bp * (x - w1 - .5f * w2);
    w2 += bp * w1;
    float air = w1 * (p.chiff * expf(-s / .035f) * 2.2f + p.noise);
    out[a + i] += gain * off * (v * on * (1 + .10f * expf(-powf((s - p.attack * 1.6f) / p.attack, 2))) + air);
  }
}

// ---------------------------------------------------------------- voices
struct Formants {
  float f[5], g[5], b[5];
};
static Formants formants(char v, bool high) {
  auto M = [](std::initializer_list<float> x) {
    Formants q;
    auto it = x.begin();
    for (int i = 0; i < 5; i++) q.f[i] = *it++;
    for (int i = 0; i < 5; i++) q.g[i] = *it++;
    for (int i = 0; i < 5; i++) q.b[i] = *it++;
    return q;
  };
  if (!high) switch (v) {
      case 'a': return M({630, 1060, 2550, 2850, 3300, 0, -6, -10, -11, -22, 80, 95, 120, 130, 140});
      case 'o': return M({410, 800, 2550, 2800, 3000, 0, -10, -13, -13, -26, 50, 80, 100, 120, 120});
      case 'e': return M({400, 1650, 2550, 3200, 3580, 0, -13, -12, -15, -22, 70, 85, 100, 120, 120});
      case 'i': return M({290, 1870, 2750, 3250, 3540, 0, -15, -17, -20, -30, 45, 90, 100, 120, 120});
      case 'u': return M({340, 640, 2600, 2850, 3300, 0, -16, -20, -18, -28, 50, 65, 100, 120, 120});
      default: return M({250, 1000, 2200, 2700, 3300, -8, -30, -34, -36, -40, 60, 120, 160, 180, 200});
    }
  switch (v) {
    case 'a': return M({800, 1180, 2850, 3700, 4900, 0, -6, -26, -22, -46, 90, 95, 130, 140, 150});
    case 'o': return M({460, 820, 2800, 3750, 4900, 0, -10, -24, -24, -48, 75, 85, 120, 135, 140});
    case 'e': return M({400, 1900, 2750, 3600, 4900, 0, -17, -16, -30, -50, 70, 105, 125, 150, 200});
    case 'i': return M({290, 2140, 2950, 3850, 4900, 0, -13, -24, -26, -44, 65, 95, 110, 130, 140});
    case 'u': return M({340, 720, 2700, 3750, 4900, 0, -15, -32, -36, -56, 60, 70, 170, 180, 200});
    default: return M({270, 1050, 2300, 2900, 3700, -8, -28, -34, -38, -44, 70, 130, 170, 190, 210});
  }
}
// x in turns
static inline float fsin(float x) {
  x -= floorf(x + .5f);
  float y = 8 * x - 16 * x * fabsf(x);
  return y * (.775f + .225f * fabsf(y));
}
void addSinger(Wave& out, const std::vector<SungNote>& line, int part, int index, float gain) {
  if (line.empty()) return;
  Rand r{h32(part * 1009 + index * 7919 + 77)};
  const int H = 64;
  const bool high = part < 2;
  const float tract = 1 + (high ? .05f : .06f) * r.n() +
                      (part == 1   ? -.05f
                       : part == 3 ? -.05f
                                   : 0),
              rate = 4.9f + r.u() * 1.1f, depth = (high ? 24 : 15) + 10 * r.u(), late = .012f + .038f * r.u(),
              tune = r.n() * 6, tilt = 1.25f + .30f * r.u();
  float phase[60];
  for (float& p : phase) p = r.u();
  float amp[60] = {}, jit = 0, jit2 = 0, level_ = 0, nz1 = 0, nz2 = 0;
  Formants F = formants(line[0].vowel, high);
  float pitch = line[0].midi - .5f, vphase = r.u();
  double t0 = line.front().t - .1, t1 = line.back().t + line.back().d + .6;
  size_t a = (size_t)std::max(0.0, t0 * SR), b = std::min(out.size(), (size_t)(t1 * SR));
  size_t j = 0;
  std::vector<float> buf(H);
  for (size_t i = a; i + H < b; i += H) {
    double t = i / (double)SR - late;
    while (j + 1 < line.size() && t >= line[j + 1].t) j++;
    const SungNote& n = line[j];
    float in = (float)(t - n.t), left = (float)(n.t + n.d - t);
    bool sounding = in >= 0 && left > 0, tied = j + 1 < line.size() && line[j + 1].t < n.t + n.d + .03 && left < .12f;
    float dt = H / (float)SR,
          want = sounding ? n.vel * ease(in / (high ? .16f : .12f) + .25f) *
                                (.86f + .20f * sinf(3.14159f * std::clamp(in / std::max(.2f, (float)n.d), 0.f, 1.f)))
                          : 0;
    if (tied && sounding) want *= .80f + .20f * left / .12f;
    level_ += (want - level_) * (1 - expf(-dt / (want > level_ ? .055f : .11f)));
    pitch += (n.midi - pitch) * (1 - expf(-dt / .032f));
    jit += -jit * dt * 6 + r.n() * .035f;
    jit2 += -jit2 * dt * .8f + r.n() * .010f;
    vphase += rate * dt * (1 + .06f * r.n());
    if (vphase > 1) vphase -= 1;
    float vib = depth * ease((in - .28f) / .7f) * sinf(TAU * vphase), cents = tune + vib + 5 * jit + 6 * jit2,
          hz = 440 * powf(2, (pitch - 69 + cents / 100) / 12);
    char v = in < .055f && (j == 0 || line[j - 1].t + line[j - 1].d < n.t - .05) ? 'm' : n.vowel;
    Formants G = formants(v, high);
    float k = 1 - expf(-dt / .045f);
    for (int q = 0; q < 5; q++) {
      F.f[q] += (G.f[q] - F.f[q]) * k;
      F.g[q] += (G.g[q] - F.g[q]) * k;
      F.b[q] += (G.b[q] - F.b[q]) * k;
    }
    if (level_ < 1e-4f && !sounding) {
      for (float& x : amp) x = 0;
      continue;
    }
    std::fill(buf.begin(), buf.end(), 0.f);
    int K = std::min(58, (int)(5200 / hz));
    float effort = .7f + .5f * level_;
    for (int h = 1; h <= 58; h++) {
      float f = hz * h, A = 0;
      if (h <= K) {
        for (int q = 0; q < 5; q++) {
          float c = F.f[q] * tract;
          if (q == 0 && high) c = std::max(c, hz * 1.02f);
          float bw = F.b[q] * (high ? 1.25f : 1.1f), x = (f * f - c * c) / (f * bw + 1);
          A += db(F.g[q]) / sqrtf(1 + x * x);
        }
        A *= powf(h, -tilt / effort * .92f) * level_ * (1 + .05f * jit);
      }
      float A0 = amp[h], dA = (A - A0) / H, p = phase[h], inc = f / SR;
      if (A0 > 1e-6f || A > 1e-6f) {
        float* o = buf.data();
        for (int s = 0; s < H; s++) o[s] += (A0 + dA * s) * fsin(p + inc * s);
      }
      p += inc * H;
      phase[h] = p - floorf(p);
      amp[h] = A;
    }
    float bc = 2 * sinf(TAU / 2 * F.f[1] * tract * 1.6f / SR);
    for (int s = 0; s < H; s++) {
      float x = r.u() * 2 - 1;
      nz1 += bc * (x - nz1 * .6f - nz2);
      nz2 += bc * nz1;
      out[i + s] += gain * (buf[s] + nz1 * .010f * level_);
    }
  }
}

// ---------------------------------------------------------------- bells and tools
void addBell(Wave& out, double t, float hz, float gain, float size) {  // a minor-third bell; hz is the strike note
  static const float R[][3] = {{.5f, .42f, 1.0f},   {1.0f, .62f, .62f},   {1.183f, .58f, .52f}, {1.506f, .20f, .40f},
                               {2.0f, .80f, .34f},  {2.514f, .24f, .22f}, {2.662f, .22f, .20f}, {3.011f, .42f, .17f},
                               {3.70f, .10f, .12f}, {4.166f, .32f, .11f}, {5.433f, .22f, .08f}, {6.796f, .15f, .055f},
                               {8.215f, .09f, .04f}};
  Rand r{h32((uint32_t)(t * 1000) + (uint32_t)hz)};
  size_t a = (size_t)(t * SR), n = (size_t)(SR * 14 * size);
  for (auto& q : R) {
    float f = hz * q[0], tau = 5.6f * size * q[2], beat = 1 + .0011f * r.u(), p = r.u(), p2 = r.u();
    if (f > 14000) continue;
    float g = gain * q[1] * .5f;
    size_t m = std::min(n, (size_t)(tau * 8 * SR));
    float d = expf(-1 / (tau * SR)), e = 1;
    for (size_t i = 0; i < m && a + i < out.size(); i++) {
      e *= d;
      float on = std::min(1.f, i / 90.f);
      out[a + i] += g * e * on *
                    (fsin(p + (float)fmod(f * (double)i / SR, 1.0)) +
                     .7f * fsin(p2 + (float)fmod(f * beat * (double)i / SR, 1.0)));
    }
  }
  float w = 0;
  for (size_t i = 0; i < 2400 && a + i < out.size(); i++) {
    float x = r.u() * 2 - 1;
    w += .35f * (x - w);
    out[a + i] += gain * .35f * w * expf(-(float)i / 260);
  }
}
void addChisel(Wave& out, double t, float gain, uint32_t seed) {
  Rand r{h32(seed)};
  size_t a = (size_t)(t * SR);
  float base = 1900 + 2600 * r.u();
  static const float K[] = {1, 1.71f, 2.43f, 3.32f};
  float g[4], tau[4], ph[4];
  for (int k = 0; k < 4; k++) {
    g[k] = (.3f + r.u()) / (1 + k * .7f);
    tau[k] = (.055f + .05f * r.u()) / (1 + k);
    ph[k] = r.u();
  }
  float w = 0;
  for (int i = 0; i < 14000 && a + i < out.size(); i++) {
    float s = i / (float)SR, v = 0;
    for (int k = 0; k < 4; k++)
      if (base * K[k] < 15000) v += g[k] * expf(-s / tau[k]) * fsin(ph[k] + base * K[k] * s);
    float x = r.u() * 2 - 1;
    w += .5f * (x - w);
    out[a + i] += gain * (.35f * v + (x - w) * .8f * expf(-s / .0022f) + w * .5f * expf(-s / .010f));
  }
}
void addKnock(Wave& out, double t, float gain, uint32_t seed) {
  Rand r{h32(seed * 3 + 1)};
  size_t a = (size_t)(t * SR);
  float f0 = 95 + 90 * r.u(), p = r.u(), w = 0, w2 = 0;
  for (int i = 0; i < 12000 && a + i < out.size(); i++) {
    float s = i / (float)SR, x = r.u() * 2 - 1;
    w += .10f * (x - w);
    w2 += .03f * (x - w2);
    out[a + i] +=
        gain * (fsin(p + f0 * s) * expf(-s / .035f) * .55f + fsin(p + f0 * 2.7f * s) * expf(-s / .018f) * .30f +
                w * 1.8f * expf(-s / .016f) + w2 * 2.2f * expf(-s / .05f));
  }
}
