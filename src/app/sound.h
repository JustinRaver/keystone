// What the app lets you hear: the finished music of the film, and the church itself, played live into the traced room.
#pragma once
#import <AVFoundation/AVFoundation.h>
#import <QuartzCore/QuartzCore.h>
#include "../audio/audio.h"
#include "../physics/record.h"
#include <array>

class Hall {  // every source in the church, heard from where the listener stands. run() belongs to the audio thread
 public:
  enum Source { ORGAN, CHOIR_N, CHOIR_S, STONES, WORK, SOURCES };
  static constexpr int LOW = 36, HIGH = 91;
  Hall();
  ~Hall();
  void key(int midi, bool down) {
    if (midi >= LOW && midi <= HIGH) held[midi] = down;
  }
  bool down(int midi) const { return midi >= LOW && midi <= HIGH && held[midi]; }
  void draw(uint32_t mask) { stops = mask; }  // the stops of the organ, one bit for each
  void silence() {
    for (auto& k : held) k = false;
  }
  void part(Source s, Wave w);  // once for each source: its dry sound
  void air(Wave l, Wave r);     // wind and birds, heard outside
  void room(Source s, const Impulse& h) { hall.set(s, h); }
  void level(Source s, float g) { want[s] = g; }
  void levelAir(float g) { wantAir = g; }
  void levelPipes(float g) { pipeGain = g; }  // the keys that the visitor plays
  void seek(double t) { jump = t; }           // the place in the music
  double songAt() const { return where; }
  void fallAt(double t, float rate) {
    stoneAt = t;
    stoneRate = rate;
  }
  void run(float* l, float* r, int n);

 private:
  struct Voice {
    int stop = -1, midi = 0;
    const Pipe* p = nullptr;
    double phase = 0;
    float t = 0, off = -1, w1 = 0, w2 = 0, drift = 0, band = 0;
    uint32_t seed = 1;
  };
  void block();
  void pipes(float* out);
  void limit();
  std::array<std::atomic<bool>, 128> held{};
  std::atomic<uint32_t> stops{0};
  std::array<std::atomic<float>, SOURCES> want{};
  std::atomic<float> wantAir{0}, stoneRate{0}, pipeGain{1};
  std::atomic<double> jump{-1}, where{0}, stoneAt{0};
  std::array<std::atomic<const Wave*>, SOURCES> dry{};
  std::atomic<const Wave*> windL{nullptr}, windR{nullptr};
  std::vector<std::unique_ptr<Wave>> kept;
  std::mutex keep;
  std::array<Voice, 200> voice;
  LiveRoom hall{SOURCES};
  float have[SOURCES] = {}, haveAir = 0, in[SOURCES][LiveRoom::B], outL[LiveRoom::B] = {}, outR[LiveRoom::B] = {},
        nextL[LiveRoom::B] = {}, nextR[LiveRoom::B] = {}, gain = 1, gainTo = 1, need = 1;
  size_t song = 0, loop = 0;
  double stone = 0;
  int left = 0;
};

// where the sources stand, where they face, and how much of their sound goes forward
extern const f3 SRC[Hall::SOURCES], FACE[Hall::SOURCES];
extern const float NARROW[Hall::SOURCES];
// measured with --hall: near -13 dB in the nave
const float LOUD_ORGAN = 2.2f, LOUD_CHOIR = 5.8f, LOUD_STONES = 4.95f, LOUD_PIPES = .10f, LOUD_WORK = 1;
const float LIFT = 5;  // the ears get used to the quiet outside, as the eyes do to the dark
Wave readMono(NSString* path);
// The recorded impacts and cracks as one dry sound, in real time. It takes some seconds, so data.sh writes it to
// stones.m4a
Wave noiseOfFall(const Record& r);

@interface Speaker : NSObject
- (BOOL)openFilm:(NSString*)path;
- (void)playFilmFrom:(double)t;
- (void)pauseFilm;
- (double)filmTime;
- (BOOL)filmPlays;
- (void)unplug;  // for tests: stops the engine, as the system does when the headphones change
- (void)start;
@property(nonatomic) float filmLevel;
@property(nonatomic) BOOL mute;
@property(readonly) Hall* hall;
@end
