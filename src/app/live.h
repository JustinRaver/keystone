// The world of the app: one church, one light, one camera. The picture thread owns it. The interface sends wishes and
// reads reports.
#pragma once
#include "film.h"
#include "sound.h"
#import <QuartzCore/QuartzCore.h>
#include <deque>
#include <mutex>
#include <condition_variable>
#include <thread>

enum Panel { P_FILM, P_BUILD, P_LIGHT, P_WEIGHT, P_SOUND, PANELS };
// hour and day: when its light is best
struct Place {
  const char* name;
  f3 eye, at;
  float fov, hour, day;
};
const std::vector<Place>& places();

struct World {
  // reel 0: the building of the church, 1: the fall
  int panel = P_FILM, reel = 0;
  double film = 0;
  bool plays = true;
  // the work goes from 0 to 1; 2: finished, no scaffolds
  float work = 2;
  bool building = false;
  float pace = 1 / 80.f;
  float hourTo = -1;  // the day runs on to this hour
  Weather sky;
  f3 eye = v3(-55, 1.7f, 0), speed = v3(0, 0, 0);
  float yaw = 0, pitch = 0, yawTo = 0, pitchTo = 0, fov = 62, fovTo = 62, roll = 0, sink = 0;
  bool walks = false;
  // the view of the forces
  bool forces = false, slice = false;
  float xray = 0, front = 62, sliceX = -29.4f, thin = 0;
  // the flying buttresses are away
  bool taken = false, falls = false;
  float fall = -Fall::LEAVE, rate = 1;
  // bare: a picture is wanted without the interface
  bool music = true, waves = true, bare = false;
  // a change behind a short dark moment
  int go = -1, goPanel = -1;
  double goFilm = -1;
  float dark = 0;
  bool over = false, lit = false;
  int inner = -1;
  f2 pick = v2(-1, -1);
  void aim(f3 at) {
    f3 d = norm(at - eye);
    yaw = yawTo = atan2f(d.z, d.x);
    pitch = pitchTo = asinf(clampf(d.y, -1, 1));
  }
  // out of the film, into the church as the film shows it
  void leave() {
    if (panel != P_FILM) return;
    panel = taken || forces ? P_WEIGHT : work < 1.5f ? P_BUILD : P_LIGHT;
    falls = false;
  }
  f3 ahead() const { return v3(cosf(yaw) * cosf(pitch), sinf(pitch), sinf(yaw) * cosf(pitch)); }
};
struct Tag {
  bool on = false;
  f2 at = v2(0, 0);
  std::string name, what, load;
};
struct Report {
  World w;
  Tag tag;
  std::string shot;
  double length = 1;
  uint32_t laid = 0, stones = 0;
  float echo = 0, fallLength = 0;
  float gpu = 0, fps = 0, held = 0;  // held: GB in the memory of the GPU
  int inner = 0;
  bool ready = false, forces = false, fall = false;
  bool inside = false;
  std::string note;
};

class Live {
 public:
  Live(CAMetalLayer* layer, Speaker* sound, NSString* files);
  ~Live();
  void start();
  void stop();
  void tell(std::function<void(World&)> f) {
    std::lock_guard<std::mutex> g(m);
    wishes.push_back(std::move(f));
  }
  Report report() {
    std::lock_guard<std::mutex> g(m);
    return said;
  }
  void size(int w, int h) {
    std::lock_guard<std::mutex> g(m);
    wantW = w;
    wantH = h;
    sized = CACurrentMediaTime();
  }
  // saves the present view, calculated with care, at 3840 x 2160
  void picture(std::string path) {
    std::lock_guard<std::mutex> g(m);
    picturePath = std::move(path);
  }
  void peek(std::vector<uint8_t>& bgra, int& w, int& h);  // for tests: the next picture
  std::atomic<float> loaded{0};
  std::atomic<const char*> loading{""};
  enum { AHEAD = 1, BACK = 2, LEFT = 4, RIGHT = 8, UP = 16, DOWN = 32, FAST = 64 };
  std::atomic<uint32_t> held{0};
  std::atomic<float> scroll{0};
  Moment moment(const World& w, float inside) const;

 private:
  void run();
  void load();
  void frame();
  void move(float dt);
  void echo(id<MTLCommandBuffer> cb);
  void levels();
  void still();
  void choose();
  void resize();
  void tell(const Moment& n);
  bool savePicture(const Moment& n, const std::string& path);
  // places in the order of the work
  uint32_t stoneAt(f3 p, float T) const;
  void describe(uint32_t place, f3 p);
  CAMetalLayer* layer;
  Speaker* sound;
  NSString* files;
  std::mutex m;
  std::vector<std::function<void(World&)>> wishes;
  Report said;
  int wantW = 0, wantH = 0, outW = 0, outH = 0;
  double sized = 0;
  std::string picturePath, note;
  double noteAt = -100;
  std::thread thread;
  std::atomic<bool> quit{false};
  dispatch_group_t rest = dispatch_group_create();
  dispatch_semaphore_t flight = dispatch_semaphore_create(2);
  World w;
  Scene scene;
  std::unique_ptr<Renderer> R;
  std::unique_ptr<Fall> fall;
  std::atomic<bool> fallReady{false}, netReady{false};
  bool fallSet = false, netSet = false;
  Network net;
  std::vector<float> laidAt;
  // a new scene has its own cost: it is measured at once
  Moment last;
  bool cut = true;
  int slow = 1;  // a test: the work of a chip that needs this many times as long
  double before = 0, clock = 0;
  float dt = 1 / 60.f, inside = 0;
  int step = 0, wait = 0, seen = 0, rose = 0, barred = 0, finest = 0;
  float coming = 0;
  uint pictures = 0;
  void arrived() {
    seen = wait = rose = barred = 0;
    pictures = 10;
  }
  std::vector<uint8_t>* peekInto = nullptr;
  int peekW = 0, peekH = 0;
  std::condition_variable peeked;
  std::atomic<float> gpu{0};
  std::atomic<double> gpuEnd{0};
  float gpuMean = 0;
  Tag tag;
  f3 tagAt;
  float tagLaid = 0;
  uint pickNo = 0, pickSeen = 0;
  f3 pickFrom = v3(0, 0, 0), pickTo = v3(0, 0, 0);
  std::vector<Feeler> asked;
  float wide = 12;
  // keys that went down a moment ago
  struct Struck {
    double at;
    int midi;
  };
  std::vector<Struck> struck;
  bool pressed[128] = {};
  float crowd = 1;
  void ripples();
  // t60 is 0 where the echo is too weak to hear
  struct Round {
    std::vector<int> source;
    std::vector<Renderer::Ears> ears;
  };
  std::unique_ptr<Round> round;
  bool heardFalls = false;
  bool falls() const { return w.panel == P_FILM ? w.reel == 1 : w.taken; }
  f3 heardFrom = v3(1e9f, 0, 0), heardLook = v3(0, 0, 0);
  float heardFall = -9, heardWork = -9;
  std::atomic<int> making{0};
  std::atomic<float> t60{0};
};
