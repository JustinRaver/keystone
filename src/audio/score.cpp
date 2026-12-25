// The piece. One chant line; then the same line in parallel fifths over a drone; then four voices; then the organ, with
// the chant in the pedal.
// The music follows the history of the building: that is how sacred music itself grew between 1100 and 1400.
#include "audio.h"
#include <map>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <dispatch/dispatch.h>

static const double Q = 60.0 / 72;  // a quarter note
struct N {
  double t, d;
  int midi;
};
static int pitchOf(const char*& s) {
  static const int P[] = {9, 11, 0, 2, 4, 5, 7};
  int m = P[*s++ - 'A'];
  if (*s == '#') {
    m++;
    s++;
  } else if (*s == 'b') {
    m--;
    s++;
  }
  int o = *s++ - '0';
  return m + 12 * (o + 1);
}
static std::vector<N> notes(int bar, const char* s) {
  // "D4:2 r:1 ..." from the start of a bar (counted from 1), lengths in quarters
  std::vector<N> o;
  double t = (bar - 1) * 4;
  while (*s) {
    if (*s == ' ' || *s == '|') {
      s++;
      continue;
    }
    int m = -1;
    if (*s == 'r') s++;
    else m = pitchOf(s);
    s++;
    char* e;
    double d = strtod(s, &e);
    s = e;
    if (m >= 0) o.push_back({t * Q, d * Q, m});
    t += d;
  }
  return o;
}
static const char* CHANT =
    "D3:1.5 C3:.5 D3:.5 F3:.5 G3:.5 F3:.5 | A3:2 G3:.5 A3:.5 C4:.5 A3:.5 | A3:.5 G3:.5 F3:.5 G3:.5 E3:.5 F3:.5 D3:.5 "
    "C3:.5 | D3:3.4 r:.6";
static const char* CHANT_VOWELS =
    "aeeieooeaoaeieooea"
    "o";
static void sing(std::vector<SungNote>& l, const std::vector<N>& n, const char* v, float vel, int shift = 0) {
  size_t k = strlen(v);
  for (size_t i = 0; i < n.size(); i++) l.push_back({n[i].t, n[i].d, (float)n[i].midi + shift, v[i % k], vel});
}

// tones: the figure's notes from low to high
struct Chord {
  std::vector<int> tones;
  int bass;
};
static Chord chord(const char* name) {  // "Dm/A": triad in close position over three octaves
  const char* s = name;
  static const int P[] = {9, 11, 0, 2, 4, 5, 7};
  int r = P[*s++ - 'A'];
  if (*s == '#') {
    r++;
    s++;
  } else if (*s == 'b') {
    r--;
    s++;
  }
  bool minor = false, seven = false;
  if (*s == 'm') {
    minor = true;
    s++;
  }
  if (*s == '7') {
    seven = true;
    s++;
  }
  int bass = r;
  if (*s == '/') {
    s++;
    bass = P[*s++ - 'A'];
    if (*s == '#') bass++;
    else if (*s == 'b') bass--;
  }
  Chord c;
  for (int o = 5; o <= 7; o++)
    for (int k : {0, minor ? 3 : 4, 7}) c.tones.push_back(((r + 12) % 12) + k + 12 * o);
  if (seven)
    for (int o = 5; o <= 7; o++) c.tones.push_back((r + 12) % 12 + 10 + 12 * o);
  std::sort(c.tones.begin(), c.tones.end());
  std::vector<int> t;
  for (int x : c.tones)
    if (x >= 60 && x <= 86) t.push_back(x);
  c.tones = t;
  c.bass = (bass + 12) % 12 + 36;
  return c;
}
struct Rank {
  int stop;
  float gain;
};
typedef std::vector<Rank> Registration;
static const Registration SOFT = {{BOURDON8, .8f}, {FLUTE4, .5f}},
                          STRINGS = {{GAMBA8, .8f}, {CELESTE8, .8f}, {BOURDON8, .35f}},
                          FOUND = {{PRINCIPAL8, .8f}, {BOURDON8, .6f}, {OCTAVE4, .5f}},
                          PLENUM = {{PRINCIPAL8, .8f},
                                    {BOURDON8, .4f},
                                    {OCTAVE4, .65f},
                                    {SUPER2, .55f},
                                    {MIXTURE, .55f}},
                          TUTTI = {{PRINCIPAL8, .8f}, {OCTAVE4, .65f},  {SUPER2, .5f},
                                   {MIXTURE, .6f},    {TRUMPET8, .75f}, {CLARION4, .4f}},
                          PED_SOFT = {{BOURDON16, .38f}, {BOURDON8, .42f}},
                          PED = {{PRINCIPAL16, .30f}, {BOURDON16, .30f}, {PRINCIPAL8, .42f}, {OCTAVE4, .2f}},
                          PED_FULL = {{CONTRA32, .16f}, {PRINCIPAL16, .26f}, {BOURDON16, .20f}, {PRINCIPAL8, .40f},
                                      {OCTAVE4, .28f},  {BOMBARDE16, .34f},  {TRUMPET8, .38f}};

struct Part {
  std::vector<SungNote> line;
};
void perform(Song& S, std::vector<Tone>* tones) {
  size_t len = (size_t)(SONG * SR);
  for (Wave* w : {&S.organ, &S.choirN, &S.choirS, &S.bells, &S.work, &S.airL, &S.airR}) w->assign(len, 0.f);
  // ---- voices
  std::vector<SungNote> solo, men, fifth, drone, SATB[4];
  auto chant = notes(1, CHANT);
  sing(solo, chant, CHANT_VOWELS, .85f);
  {
    std::vector<N> last(chant.begin() + 11, chant.end());
    sing(men, last, "aeieooeao", .60f);
    auto again = notes(5, CHANT);
    sing(men, again, CHANT_VOWELS, .80f);
    sing(fifth, again, CHANT_VOWELS, .70f, 7);
    sing(drone, notes(5, "D2:3.8 r:.2 A2:3.8 r:.2 A2:3.8 r:.2 D2:3.6 r:.4"), "o", .7f);
    sing(solo, again, CHANT_VOWELS, .55f);
  }
  const char* III[4] = {
      "A4:2 D5:2 | C5:4 | D5:2 C5:2 | D5:2 C#5:1.8 r:.2", "F4:4 | F4:2 E4:2 | F4:2 F4:2 | E4:3.8 r:.2",
      "D4:2 A3:2 | A3:2 G3:2 | Bb3:2 C4:2 | Bb3:2 A3:1.8 r:.2", "D3:4 | F3:2 C3:2 | Bb2:2 A2:2 | G2:2 A2:1.8 r:.2"};
  for (int p = 0; p < 4; p++) sing(SATB[p], notes(9, III[p]), "aoaeao", .72f);
  const char* IV = "A4:3.9 r:.1 | D5:2 C5:2 | Bb4:2 A4:1.9 r:.1 | D5:2 B4:2 | C5:2 A4:2 | D5:2 C#5:1.9 r:.1";
  sing(SATB[0], notes(13, IV), "a", .80f);
  sing(SATB[2], notes(13, IV), "a", .85f, -12);
  sing(SATB[1], notes(13, "F4:3.9 r:.1 | F4:2 F4:2 | G4:2 E4:1.9 r:.1 | F4:2 G4:2 | G4:2 F4:2 | F4:2 E4:1.9 r:.1"), "a",
       .70f);
  sing(SATB[3],
       notes(13, "D3:2 C3:1.9 r:.1 | Bb2:2 A2:2 | G2:2 A2:1.9 r:.1 | D3:2 G2:2 | C3:2 F2:2 | Bb2:2 A2:1.9 r:.1"), "a",
       .75f);
  const char* V[4] = {"C5:2 E5:2 | D5:2 F5:2 | F5:1 D5:1 C5:2 | Eb5:2 D5:1 C#5:1 | D5:4.6 r:.4",
                      "A4:2 G4:2 | G4:2 A4:2 | Bb4:2 A4:2 | G4:2 E4:2 | F#4:4.6 r:.4",
                      "C4:2 C4:2 | Bb3:2 D4:2 | D4:2 C4:2 | Bb3:2 A3:2 | A3:4.6 r:.4",
                      "F2:2 C3:2 | G2:2 D3:2 | Bb2:2 F2:2 | Eb3:2 A2:2 | D3:4.6 r:.4"};
  for (int p = 0; p < 4; p++) sing(SATB[p], notes(19, V[p]), "a", 1.0f);
  const char* VI[4] = {
      "C5:3 A4:1 | A4:2 D5:1 C5:1 | D5:3 C5:.8 r:.2 | G4:2 C5:2 | E5:2 D5:1 C5:1 | Bb4:2 C5:1 Bb4:1 | A4:3.8 r:.2 | "
      "F5:4 | F5:2 E5:2 | E5:3.6 r:.4",
      "F4:4 | F4:4 | F4:3.8 r:.2 | F4:2 E4:2 | A4:4 | G4:4 | F4:3.8 r:.2 | Bb4:4 | A4:2 G4:2 | G4:3.6 r:.4",
      "A3:2 C4:2 | C4:2 A3:2 | A3:3.8 r:.2 | G3:4 | C4:2 F4:2 | D4:2 E4:2 | C4:3.8 r:.2 | D4:2 Db4:2 | C4:2 Bb3:2 | "
      "C#4:3.6 r:.4",
      "F3:4 | D3:4 | Bb2:3.8 r:.2 | C3:4 | A2:2 D3:2 | G2:2 C3:2 | F3:2 D3:1.8 r:.2 | Bb2:2 G2:2 | C3:4 | A2:3.6 r:.4"};
  for (int p = 0; p < 4; p++) sing(SATB[p], notes(24, VI[p]), p == 0 ? "oaoeaoa" : "ooauoe", .50f);
  sing(SATB[0], notes(38, "A4:3.9 r:.1 | C5:2 Bb4:2 | A4:2 B4:1.9 r:.1 | D5:2 E5:1.95 r:.05"), "a", .85f);
  sing(SATB[2], notes(38, "D4:3.9 r:.1 | G3:2 Bb3:2 | A3:2 B3:1.9 r:.1 | F4:2 G4:1.95 r:.05"), "a", .85f);
  sing(SATB[1], notes(38, "F4:3.9 r:.1 | E4:2 F4:2 | F4:2 G4:1.9 r:.1 | Bb4:2 G4:1.95 r:.05"), "a", .75f);
  sing(SATB[3], notes(38, "D3:3.9 r:.1 | C3:2 D3:2 | D3:2 G2:1.9 r:.1 | Bb2:2 C3:1.95 r:.05"), "a", .8f);
  const char* VIII[4] = {
      "F#5:2 E5:2 | D5:2 F#5:1 E5:1 | D5:2 F#5:2 | G5:2 D5:1 C#5:1 | D5:2 E5:2 | F#5:4 | F#5:4.5 r:.5",
      "A4:2 A4:2 | B4:2 A4:2 | B4:2 A4:2 | B4:2 A4:1 G4:1 | Bb4:2 G4:2 | A4:4 | A4:4.5 r:.5",
      "D4:2 C#4:2 | F#4:2 C#4:2 | D4:2 D4:2 | E4:2 E4:2 | F4:2 C4:2 | D4:4 | D4:4.5 r:.5",
      "D3:2 C#3:2 | B2:2 F#2:2 | G2:2 F#2:2 | E3:2 A2:2 | Bb2:2 C3:2 | D3:4 | D3:4.5 r:.5"};
  for (int p = 0; p < 4; p++) sing(SATB[p], notes(42, VIII[p]), "a", 1.05f);

  struct Singer {
    const std::vector<SungNote>* l;
    int part, idx;
    float g;
    bool north;
  };
  std::vector<Singer> C;
  C.push_back({&solo, 2, 0, 1.0f, true});
  for (int i = 0; i < 7; i++) C.push_back({&men, i % 2 ? 3 : 2, 10 + i, .42f, i % 2 == 0});
  for (int i = 0; i < 6; i++) C.push_back({&fifth, 2, 30 + i, .40f, i % 2 == 1});
  for (int i = 0; i < 5; i++) C.push_back({&drone, 3, 50 + i, .50f, i % 2 == 0});
  static const int COUNT[4] = {8, 6, 7, 7};
  static const float G[4] = {.30f, .36f, .38f, .46f};
  for (int p = 0; p < 4; p++)
    for (int i = 0; i < COUNT[p]; i++) C.push_back({&SATB[p], p, 70 + i, G[p], (i + p) % 2 == 0});

  // ---- organ
  struct Key {
    int stop, midi;
    double t, d;
    float g;
  };
  std::vector<Key> K;
  auto press = [&](const Registration& R, int m, double t, double d, float g) {
    for (const Rank& r : R) K.push_back({r.stop, m, t, d, r.gain * g});
  };
  auto hold = [&](const Registration& R, int bar, const char* s, float g, int shift = 0, double gap = .03) {
    for (const N& n : notes(bar, s)) press(R, n.midi + shift, n.t, n.d - gap, g);
  };
  for (int p = 0; p < 3; p++) hold(SOFT, 9, III[p], .30f);
  hold(PED_SOFT, 9, III[3], .38f);
  static const int FIG[2][8] = {{4, 2, 3, 1, 4, 2, 5, 2}, {5, 3, 4, 2, 3, 1, 4, 2}};
  auto figure = [&](const Registration& R, double q0, const std::vector<const char*>& ch, int per, float g0, float g1,
                    bool left) {
    // 'per' sixteenths for each chord
    int total = (int)ch.size() * per;
    for (int i = 0; i < total; i++) {
      Chord c = chord(ch[i / per]);
      int k = FIG[(i / 8) & 1][i & 7];
      k = std::min<int>(k, (int)c.tones.size() - 1);
      float g = g0 + (g1 - g0) * i / total;
      press(R, c.tones[k], (q0 + i * .25) * Q, .25 * Q * .86, g);
      if (left && i % 4 == 2)
        for (int j = 0; j < 3; j++) press(FOUND, c.tones[j] - 12, (q0 + i * .25) * Q, .5 * Q * .5, g * .55f);
    }
  };
  figure(SOFT, 48, {"Dm", "Dm", "Bb", "F", "Gm", "A"}, 8, .30f, .42f, false);
  figure(FOUND, 60, {"Dm", "G", "C", "F", "Bb", "A"}, 8, .26f, .42f, false);
  hold(PED_SOFT, 13, "D2:2 C2:2 | Bb1:2 A1:2 | G1:2 A1:2", .50f);
  hold(PED, 16, "D2:2 G1:2 | C2:2 F1:2 | Bb1:2 A1:2", .46f);
  hold(SOFT, 13, "F4:4 | F4:2 F4:2 | G4:2 E4:2 | F4:2 G4:2 | G4:2 F4:2 | F4:2 E4:2", .26f);
  hold(SOFT, 13, "A3:4 | D4:2 C4:2 | Bb3:2 A3:2 | A3:2 D4:2 | E4:2 C4:2 | D4:2 C#4:2", .26f);
  figure(PLENUM, 72, {"F", "C", "Gm", "Dm", "Bb", "F", "Eb", "A"}, 8, .32f, .46f, false);
  for (int p = 0; p < 3; p++) hold(FOUND, 19, V[p], .42f);
  hold(PED_FULL, 19, "F1:2 C2:2 | G1:2 D2:2 | Bb1:2 F1:2 | Eb2:2 A1:2 | D2:4.5 r:.5", .46f);
  for (int m : {62, 66, 69, 74, 78, 81}) press(PLENUM, m, 88 * Q, 4.4 * Q, .30f);
  for (int m : {50, 57, 62}) press(FOUND, m, 88 * Q, 4.4 * Q, .4f);
  for (int p = 0; p < 3; p++) hold(STRINGS, 24, VI[p], .20f, 0, -.05);
  hold(STRINGS, 24, VI[0], .10f, 12, -.05);
  hold(PED_SOFT, 24, VI[3], .30f, 0, -.05);
  // night: the chant in the pedal, twice as slow, under the figure
  std::vector<const char*> H = {"Dm",   "Dm", "Dm",  "C",  "Dm",  "F",    "Gm", "Bb/F", "Dm/A", "Dm/A", "A",
                                "A7",   "Gm", "F/A", "C",  "F/A", "Dm/A", "Gm", "Bb/F", "C/G",  "C/E",  "Dm/F",
                                "Bb/D", "C",  "Dm",  "Dm", "G/D", "G/D",  "Bb", "Bb",   "C",    "C"};
  {
    std::vector<const char*> a(H.begin(), H.begin() + 8), b(H.begin() + 8, H.begin() + 16), c(H.begin() + 16, H.end());
    figure(FOUND, 132, a, 4, .30f, .44f, false);
    figure(PLENUM, 140, b, 4, .34f, .46f, true);
    figure(TUTTI, 148, c, 4, .34f, .50f, true);
  }
  hold(PED, 34, "D2:3 C2:1 | D2:1 F2:1 G2:1 F2:1", .60f);
  hold(PED_FULL, 36, "A1:4 | G1:1 A1:1 C2:1 A1:1 | A1:1 G1:1 F1:1 G1:1 | E1:1 F1:1 D1:1 C2:1 | D2:4 | Bb1:2 C2:2",
       .50f);
  hold(PED, 34,
       "D3:3 C3:1 | D3:1 F3:1 G3:1 F3:1 | A3:4 | G3:1 A3:1 C4:1 A3:1 | A3:1 G3:1 F3:1 G3:1 | E3:1 F3:1 D3:1 C3:1 | "
       "D3:4 | Bb2:2 C3:2",
       .34f);
  figure(TUTTI, 164, {"D", "A/C#", "Bm", "F#m", "G", "D/F#", "Em", "A", "Bb", "C"}, 8, .32f, .46f, false);
  figure(TUTTI, 184, {"D", "D", "D", "D"}, 8, .46f, .40f, false);
  for (int p = 0; p < 3; p++) hold(TUTTI, 42, VIII[p], .40f);
  hold(PED_FULL, 42, "D2:2 C#2:2 | B1:2 F#1:2 | G1:2 F#1:2 | E2:2 A1:2 | Bb1:2 C2:2 | D2:4 | D2:7", .62f);
  for (int m : {50, 57, 62, 66, 69, 74, 78, 81, 86}) press(TUTTI, m, 192 * Q, 3 * Q, .30f);

  if (tones) {
    std::map<std::pair<int, int>, float> sum;
    for (const Key& k : K) sum[{(int)lround(k.t * 1000), k.midi}] += k.g;
    for (auto& e : sum) tones->push_back({e.first.first / 1000.f, (float)e.first.second, e.second});
    return;
  }
  // ---- bells
  struct Stroke {
    double t;
    float hz, g, size;
  };
  std::vector<Stroke> B;
  auto hz = [](int m) { return 440 * powf(2, (m - 69) / 12.f); };
  B.push_back({16 * Q, hz(50), .8f, 1.5f});
  B.push_back({24 * Q, hz(50), .5f, 1.5f});
  B.push_back({88 * Q, hz(50), 1, 1.5f});
  B.push_back({90 * Q, hz(57), .7f, 1.2f});
  {
    static const int BELL[] = {74, 69, 66, 62, 57, 50};
    static const double PERIOD[] = {1.62, 1.78, 1.95, 2.14, 2.41, 2.93};
    for (int k = 0; k < 6; k++) {
      double t = 180 * Q + (5 - k) * .9;
      int i = 0;
      while (t < 206 * Q) {
        float fade = (float)std::clamp((206 * Q - t) / (9 * Q), .15, 1.0);
        B.push_back({t, hz(BELL[k]), (.34f + .10f * k) * fade * (float)std::min(1.0, .5 + i * .1), .8f + .14f * k});
        t += PERIOD[k] * (1 + .012 * sin(i * 1.7 + k));
        i++;
      }
    }
  }

  // ---- render everything at the same time
  struct Task {
    std::function<void(Wave&)> run;
    Wave* bus;
  };
  std::vector<Task> T;
  for (const Singer& s : C)
    T.push_back({[=](Wave& w) { addSinger(w, *s.l, s.part, s.idx, s.g * .11f); }, s.north ? &S.choirN : &S.choirS});
  for (size_t g = 0; g < 24; g++)
    T.push_back({[&K, g](Wave& w) {
                   for (size_t i = g; i < K.size(); i += 24)
                     addPipe(w, K[i].stop, K[i].midi, K[i].t, K[i].d, K[i].g * .16f, (uint32_t)i);
                 },
                 &S.organ});
  for (size_t g = 0; g < 4; g++)
    T.push_back({[&B, g](Wave& w) {
                   for (size_t i = g; i < B.size(); i += 4) addBell(w, B[i].t, B[i].hz, B[i].g * .22f, B[i].size);
                 },
                 &S.bells});
  T.push_back({[](Wave& w) {
                 uint32_t s = 9;
                 auto u = [&] {
                   s = s * 1664525u + 1013904223u;
                   return (s >> 8) / 16777216.0;
                 };
                 double t = 13.0;
                 while (t < 75.5) {
                   double busy = std::clamp((t - 13) / 8, .15, 1.0) * (t > 68 ? (75.5 - t) / 7.5 : 1);
                   t += -log(u() + 1e-6) / (7.5 * busy + .4);
                   addChisel(w, t, (float)(.05 + .16 * u() * u()), (uint32_t)(t * 977));
                   if (u() < .75) addKnock(w, t + u() * .3, (float)(.08 + .22 * u()), (uint32_t)(t * 577));
                   if (u() < .16) {
                     double q = t;
                     int n = 3 + (int)(u() * 4);
                     float g = (float)(.06 + .10 * u());
                     for (int k = 0; k < n; k++) {
                       q += .20 + .03 * u();
                       addChisel(w, q, g, (uint32_t)(t * 131));
                     }
                   }
                 }
               },
               &S.work});
  for (int e = 0; e < 2; e++)
    T.push_back({[e](Wave& w) {
                   // wind over the hill, larks at dawn
                   uint32_t s = 5 + e * 77;
                   auto u = [&] {
                     s = s * 1664525u + 1013904223u;
                     return (s >> 8) / 16777216.0f;
                   };
                   float a = 0, b = 0, c = 0, g1 = 0, g2 = 0;
                   for (size_t i = 0; i < w.size(); i++) {
                     float t = i / (float)SR, x = u() * 2 - 1;
                     if (i % 64 == 0) {
                       g1 += (.35f + .65f * u() - g1) * .0009f * 5;
                       g2 += (u() - g2) * .004f;
                     }
                     float out = t < 58   ? 1 - .55f * std::clamp((t - 30) / 28, 0.f, 1.f)
                                 : t < 76 ? .45f * (1 - std::clamp((t - 72) / 4, 0.f, 1.f))
                                 : t > 139
                                     ? .7f * std::clamp((t - 139) / 5, 0.f, 1.f) * std::clamp((174 - t) / 9, 0.f, 1.f)
                                     : 0;
                     out *= std::min(1.f, t / 3);
                     float f = .010f + .035f * g1 * g1;
                     a += f * (x - a);
                     b += f * (a - b);
                     c += .25f * (x - c);
                     w[i] += out * (b * 1.15f * (.4f + g1) + (c - a) * .012f * g2);
                   }
                   auto lark = [&](double t0, double dur, float g) {
                     double t = t0;
                     while (t < t0 + dur) {
                       float f0 = 2900 + 2300 * u(), f1 = f0 * (.75f + .55f * u()), d = .035f + .07f * u();
                       size_t p = (size_t)(t * SR);
                       double ph = 0;
                       for (int i = 0; i < d * SR && p + i < w.size(); i++) {
                         float z = i / (d * SR), f = f0 + (f1 - f0) * z + 260 * sinf(z * 40);
                         ph += f / SR;
                         w[p + i] += g * sinf(3.14159f * z) * sinf((float)(6.2831853 * (ph - floor(ph))));
                       }
                       t += d + .015 + .06 * u() * u();
                       if (u() < .06) t += .5;
                     }
                   };
                   s = 1234;
                   lark(2.2, 4.5, e ? .0045f : .0075f);
                   lark(9.4, 5.5, e ? .0085f : .004f);
                   lark(17, 3, e ? .003f : .004f);
                   lark(146, 7, e ? .005f : .003f);
                   lark(157, 6, e ? .003f : .005f);
                 },
                 e ? &S.airR : &S.airL});
  Task* tp = T.data();
  static dispatch_queue_t lock = dispatch_queue_create("mix", DISPATCH_QUEUE_SERIAL);
  dispatch_apply(T.size(), dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t i) {
    Wave w(len, 0.f);
    tp[i].run(w);
    dispatch_sync(lock, ^{
      Wave& b = *tp[i].bus;
      for (size_t k = 0; k < len; k++) b[k] += w[k];
    });
  });
}
