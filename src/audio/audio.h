// Sound: instruments, score and room. Mono sources at 48 kHz; the room turns them into two ears.
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

const int SR = 48000;
typedef std::vector<float> Wave;

// ---------------------------------------------------------------- instruments
enum Stop {
  BOURDON16,
  BOURDON8,
  FLUTE4,
  PRINCIPAL8,
  OCTAVE4,
  SUPER2,
  MIXTURE,
  GAMBA8,
  CELESTE8,
  TRUMPET8,
  CLARION4,
  BOMBARDE16,
  CONTRA32,
  PRINCIPAL16,
  STOPS
};
struct Pipe {
  std::vector<float> cycle;
  float hz, attack, release, chiff, noise;
};
const Pipe& pipe(int stop, int midi);
void addPipe(Wave& out, int stop, int midi, double t, double d, float gain, uint32_t seed);
// vowel: a o e i u m
struct SungNote {
  double t, d;
  float midi;
  char vowel;
  float vel;
};
// part: 0 soprano 1 alto 2 tenor 3 bass
void addSinger(Wave& out, const std::vector<SungNote>& line, int part, int index, float gain);
void addBell(Wave& out, double t, float hz, float gain, float size);
void addChisel(Wave& out, double t, float gain, uint32_t seed);
void addKnock(Wave& out, double t, float gain, uint32_t seed);  // a stone set down on its bed

// ---------------------------------------------------------------- score
const double BAR = 60.0 / 72 * 4;
const int BARS = 50;
const double SONG = BARS * BAR + 8;
// organ: west loft; choir: both rows of stalls; bells: the towers; work: chisels on the site; air: wind and birds,
// already in stereo
struct Song {
  Wave organ, choirN, choirS, bells, work;
  Wave airL, airR;
};
// one key of the organ goes down
struct Tone {
  float t, midi, gain;
};
// with tones: only lists the keys of the organ, without any sound
void perform(Song& s, std::vector<Tone>* tones = nullptr);

// ---------------------------------------------------------------- room
struct Echo {  // what the rays brought to the listener
  // bins x bands x 2 ears, energy for one unit of source power
  int bins = 0, bands = 8;
  std::vector<float> e;
  // the straight path
  float dist = 1;
  bool direct = false;
  float side = 0;
};
struct Impulse {
  Wave l, r;
  float t60 = 0, clarity = 0;
};
Impulse makeImpulse(const Echo& e, uint32_t seed);
void convolve(const Wave& dry, const Impulse& h, size_t from, size_t to, const std::function<float(double)>& window,
              float gain, Wave& outL, Wave& outR);

class LiveRoom {  // convolution in small blocks for the app; a new room fades in without a click
 public:
  static const int B = 512;
  explicit LiveRoom(int sources);
  void set(int source, const Impulse& h);                // any thread
  void run(const float* const* in, float* l, float* r);  // one block for every source
  ~LiveRoom();

 private:
  struct Impl;
  std::unique_ptr<Impl> p;
};
bool writeWav(const std::string& path, const Wave& l, const Wave& r);
