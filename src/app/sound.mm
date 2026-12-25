#include "sound.h"
#include <cmath>
static const float TURN = 6.2831853f;
static uint32_t step(uint32_t& s) {
  s ^= s << 13;
  s ^= s >> 17;
  s ^= s << 5;
  return s;
}
static float unit(uint32_t& s) { return (step(s) >> 8) / 16777216.f; }

const f3 SRC[Hall::SOURCES] = {v3(-60.5f, 19, .6f), v3(15, 1.8f, -5), v3(17, 1.8f, 5), v3(-31, 7, 0), v3(-20, 7, -3)},
         FACE[Hall::SOURCES] = {v3(1, 0, 0), v3(0, 0, 1), v3(0, 0, -1), v3(0, 1, 0), v3(0, 1, 0)};
const float NARROW[Hall::SOURCES] = {.55f, .5f, .5f, 0, 0};
Wave readMono(NSString* path) {
  NSError* e = nil;
  AVAudioFile* f = [[AVAudioFile alloc] initForReading:[NSURL fileURLWithPath:path] error:&e];
  if (!f) return {};
  AVAudioPCMBuffer* b = [[AVAudioPCMBuffer alloc] initWithPCMFormat:f.processingFormat
                                                      frameCapacity:(AVAudioFrameCount)f.length];
  if (![f readIntoBuffer:b error:&e]) return {};
  return Wave(b.floatChannelData[0], b.floatChannelData[0] + b.frameLength);
}

// all pipes are voiced before the first key is pressed
Hall::Hall() {
  dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
    for (int s = 0; s < STOPS; s++)
      for (int m = LOW; m <= HIGH; m++) pipe(s, m);
  });
}
Hall::~Hall() = default;
void Hall::part(Source s, Wave w) {
  std::lock_guard<std::mutex> g(keep);
  kept.push_back(std::make_unique<Wave>(std::move(w)));
  dry[s] = kept.back().get();
}
void Hall::air(Wave l, Wave r) {
  std::lock_guard<std::mutex> g(keep);
  kept.push_back(std::make_unique<Wave>(std::move(l)));
  windL = kept.back().get();
  kept.push_back(std::make_unique<Wave>(std::move(r)));
  windR = kept.back().get();
}
void Hall::pipes(float* out) {
  const uint32_t on = stops;
  const float loud = pipeGain;
  for (int m = LOW; m <= HIGH; m++)
    if (held[m])
      for (int s = 0; s < STOPS; s++)
        if (on >> s & 1) {
          Voice* free = nullptr;
          bool has = false;
          for (Voice& v : voice) {
            if (v.stop == s && v.midi == m && v.off < 0) {
              has = true;
              break;
            }
            if (v.stop < 0 && !free) free = &v;
          }
          if (has || !free) continue;
          Voice& v = *free;
          v = Voice();
          v.stop = s;
          v.midi = m;
          v.p = &pipe(s, m);
          v.seed = (uint32_t)(s * 7919 + m * 104729 + 1) | 1;
          v.phase = unit(v.seed) * 2048;
          v.drift = unit(v.seed) * TURN;
          v.band = std::min(.95f, 2 * sinf(TURN / 2 * std::min(v.p->hz * 2.6f, 9000.f) / SR));
        }
  for (Voice& v : voice) {
    if (v.stop < 0) continue;
    if (v.off < 0 && (!held[v.midi] || !(on >> v.stop & 1))) v.off = v.t;
    const Pipe& p = *v.p;
    const float* c = p.cycle.data();
    for (int i = 0; i < LiveRoom::B; i++) {
      float s = v.t, up = 1 - expf(-s / p.attack * 2.6f), down = v.off >= 0 ? expf(-(s - v.off) / p.release) : 1;
      double inc =
          p.hz * 2048 / SR *
          (1 + .00035f * sinf(TURN * 1.7f * s + v.drift) - .012f * expf(-s / (p.attack * .6f)) - .006f * (1 - down));
      v.phase += inc;
      if (v.phase >= 2048) v.phase -= 2048;
      int k = (int)v.phase;
      float f = (float)(v.phase - k), x = unit(v.seed) * 2 - 1;
      v.w1 += v.band * (x - v.w1 - .5f * v.w2);
      v.w2 += v.band * v.w1;
      out[i] +=
          loud * down * ((c[k] + (c[k + 1] - c[k]) * f) * up + v.w1 * (p.chiff * expf(-s / .035f) * 2.2f + p.noise));
      v.t += 1.f / SR;
    }
    if (v.off >= 0 && v.t - v.off > p.release * 6) v.stop = -1;
  }
}
void Hall::block() {
  const int B = LiveRoom::B;
  double j = jump.exchange(-1);
  if (j >= 0) song = (size_t)(j * SR);
  float goal[SOURCES];
  for (int s = 0; s < SOURCES; s++) {
    goal[s] = want[s];
    std::fill(in[s], in[s] + B, 0.f);
  }
  const Wave* first = dry[ORGAN];
  const size_t n = first ? first->size() : 0;
  if (n && song >= n) song = 0;
  for (int s : {ORGAN, CHOIR_N, CHOIR_S}) {
    const Wave* w = dry[s];
    if (!w || (goal[s] == 0 && have[s] < 1e-5f)) continue;
    for (int i = 0; i < B; i++) {
      have[s] += (goal[s] - have[s]) * .00005f;
      size_t k = song + i;
      if (k < w->size()) in[s][i] = (*w)[k] * have[s];
    }
  }
  song += B;
  where = song / (double)SR;
  if (const Wave* w = dry[WORK]; w && w->size() && (goal[WORK] > 0 || have[WORK] > 1e-5f))
    for (int i = 0; i < B; i++) {
      have[WORK] += (goal[WORK] - have[WORK]) * .0001f;
      in[WORK][i] = (*w)[loop % w->size()] * have[WORK];
      loop++;
    }
  if (const Wave* w = dry[STONES]) {  // the fall runs at the speed of the picture; slow motion also lowers the pitch
    const float rate = stoneRate;
    const double to = stoneAt;
    if (fabs(to - stone) > .10) {
      stone = to;
      have[STONES] = 0;
    }
    const float g = rate > 0 ? goal[STONES] : 0;
    if (g > 0 || have[STONES] > 1e-5f)
      for (int i = 0; i < B; i++) {
        have[STONES] += (g - have[STONES]) * .002f;
        double p = stone * SR;
        size_t k = p > 0 ? (size_t)p : 0;
        if (p > 0 && k + 1 < w->size()) {
          float f = (float)(p - k);
          in[STONES][i] = ((*w)[k] * (1 - f) + (*w)[k + 1] * f) * have[STONES];
        }
        stone += rate / SR;
      }
  }
  pipes(in[ORGAN]);
  const float* ptr[SOURCES];
  for (int s = 0; s < SOURCES; s++) ptr[s] = in[s];
  hall.run(ptr, nextL, nextR);
  const Wave *a = windL, *b = windR;
  const float wa = wantAir;
  const size_t wind = a && b ? std::min(a->size(), b->size()) : 0;
  if (wind && (wa > 0 || haveAir > 1e-5f))
    for (int i = 0; i < B; i++) {
      haveAir += (wa - haveAir) * .00004f;
      size_t k = (song + i) % wind;
      nextL[i] += (*a)[k] * haveAir;
      nextR[i] += (*b)[k] * haveAir;
    }
}
void Hall::limit() {  // looks one block ahead: the gain goes down before a loud block starts, and comes back slowly
  const int B = LiveRoom::B;
  const float TOP = .89f;
  std::copy(nextL, nextL + B, outL);
  std::copy(nextR, nextR + B, outR);
  block();
  float peak = 0;
  for (int i = 0; i < B; i++) peak = std::max({peak, fabsf(nextL[i]), fabsf(nextR[i])});
  const float now = need;
  need = peak > TOP ? TOP / peak : 1;
  gain = gainTo;
  gainTo = std::min({now, need, 1 - (1 - gain) * expf(-B / (.22f * SR))});
  left = B;
}
void Hall::run(float* l, float* r, int n) {
  for (int i = 0; i < n; i++) {
    if (!left) limit();
    int k = LiveRoom::B - left--;
    float g = gain + (gainTo - gain) * (k + 1) / LiveRoom::B;
    l[i] = outL[k] * g;
    r[i] = outR[k] * g;
  }
}

Wave noiseOfFall(const Record& rec) {
  // mortar that gives way
  const size_t N = (size_t)((rec.length() + 1.5) * SR);
  struct Hit {
    float t, mass, energy, gain;
  };
  std::vector<Hit> hit;
  for (const Knock& q : rec.knock) hit.push_back({q.t, q.mass, q.energy, 1});
  {
    size_t c = 0;
    for (const Crack& q : rec.crack)
      if (c++ % 5 == 0) hit.push_back({q.t, 3.f + c % 7, 60.f + 40 * (c % 5), .16f});
  }
  const int P = 16;
  std::vector<Wave> part(P, Wave(N, 0.f));
  Wave* out = part.data();
  const Hit* H = hit.data();
  const size_t n = hit.size();
  dispatch_apply(P, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t k) {
    Wave& w = out[k];
    for (size_t j = k; j < n; j += P) {
      const Hit& h = H[j];
      if (h.t < 0) continue;
      uint32_t seed = (uint32_t)(j * 2654435761u) | 1;
      float body = cbrtf(200 / std::max(h.mass, 2.f)), low = 62 * body * (.8f + .4f * unit(seed)),
            rock = 480 * body * (.7f + .6f * unit(seed)), a = h.gain * powf(h.energy, .42f) * .012f,
            len = .10f + .10f / body, lp = 0, b1 = 0, b2 = 0;
      const float cl = 1 - expf(-TURN * low * 2.4f / SR),
                  f = std::min(.9f, 2 * sinf(TURN / 2 * std::min(rock, 9000.f) / SR));
      size_t i0 = (size_t)(h.t * SR), m = (size_t)(len * 5 * SR);
      double ph = 0;
      float ring = 1, dull = 1, snap = 1, bend = 1;
      const float dr = expf(-1 / (len * SR)), dd = expf(-1 / (len * 1.5f * SR)), ds = expf(-1 / (.022f * SR)),
                  db = expf(-30.f / SR);
      for (size_t i = 0; i < m && i0 + i < N; i++) {
        float x = unit(seed) * 2 - 1;
        ph += TURN * low * (1 + .8f * bend) / SR;
        lp += cl * (x - lp);
        b1 += f * (x - b1 * .9f - b2);
        b2 += f * b1;
        w[i0 + i] +=
            a * std::min(1.f, i * (1500.f / SR)) * (.95f * ring * (float)sin(ph) + 2.2f * lp * dull + .55f * b1 * snap);
        ring *= dr;
        dull *= dd;
        snap *= ds;
        bend *= db;
      }
    }
  });
  // a sound file holds values up to 1
  for (int k = 1; k < P; k++)
    for (size_t i = 0; i < N; i++) part[0][i] += part[k][i];
  float top = 0;
  for (float& x : part[0]) {
    x /= 90;
    top = std::max(top, fabsf(x));
  }
  fprintf(stderr, "%zu knocks and cracks, loudest point %.2f\n", n, top);
  return std::move(part[0]);
}

@implementation Speaker {
  AVAudioEngine* _engine;
  AVAudioPlayerNode* _film;
  AVAudioSourceNode* _church;
  AVAudioFile* _file;
  double _from, _again;
  BOOL _plays;
  std::unique_ptr<Hall> _hall;
}
- (instancetype)init {
  if (!(self = [super init])) return nil;
  _engine = [AVAudioEngine new];
  _film = [AVAudioPlayerNode new];
  _hall.reset(new Hall);
  Hall* o = _hall.get();
  AVAudioFormat* f = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:SR channels:2];
  _church = [[AVAudioSourceNode alloc]
      initWithFormat:f
         renderBlock:^OSStatus(BOOL*, const AudioTimeStamp*, AVAudioFrameCount n, AudioBufferList* b) {
           o->run((float*)b->mBuffers[0].mData, (float*)b->mBuffers[1].mData, (int)n);
           return noErr;
         }];
  for (AVAudioNode* n in @[ _film, _church ]) {
    [_engine attachNode:n];
    [_engine connect:n to:_engine.mainMixerNode format:f];
  }
  _filmLevel = 1;
  return self;
}
- (void)start {
  // called with every picture. The system stops the engine when the headphones change; then the music has lost its
  // place and is started again from the place of the picture
  // a Mac without a loudspeaker: look for one every two seconds
  if (_engine.running) return;
  _plays = NO;
  const double now = CACurrentMediaTime();
  if (now < _again) return;
  NSError* e = nil;
  if (![_engine startAndReturnError:&e]) {
    _again = now + 2;
    NSLog(@"There is no sound: %@", e.localizedDescription);
  }
}
- (Hall*)hall {
  return _hall.get();
}
- (void)setFilmLevel:(float)v {
  if (v == _filmLevel) return;
  _filmLevel = v;
  _film.volume = v;
}
- (void)setMute:(BOOL)m {
  _mute = m;
  _engine.mainMixerNode.outputVolume = m ? 0 : 1;
}
- (BOOL)openFilm:(NSString*)path {
  NSError* e = nil;
  _file = [[AVAudioFile alloc] initForReading:[NSURL fileURLWithPath:path] error:&e];
  if (!_file) return NO;
  [_engine disconnectNodeOutput:_film];
  [_engine connect:_film to:_engine.mainMixerNode format:_file.processingFormat];
  return YES;
}
- (void)playFilmFrom:(double)t {
  // only then does the picture follow the music
  _from = t;
  [self start];
  if (!_file || !_engine.running) return;
  [_film stop];
  _plays = NO;
  AVAudioFramePosition a = (AVAudioFramePosition)(t * _file.processingFormat.sampleRate), n = _file.length - a;
  if (n < 100) return;
  [_film scheduleSegment:_file startingFrame:a frameCount:(AVAudioFrameCount)n atTime:nil completionHandler:nil];
  [_film play];
  _plays = YES;
}
- (void)pauseFilm {
  _from = [self filmTime];
  _plays = NO;
  [_film stop];
}
- (double)filmTime {
  if (!_plays) return _from;
  AVAudioTime *n = _film.lastRenderTime, *p = n ? [_film playerTimeForNodeTime:n] : nil;
  return p ? _from + p.sampleTime / p.sampleRate : _from;
}
- (BOOL)filmPlays {
  return _plays;
}
- (void)unplug {
  [_engine stop];
}
@end
