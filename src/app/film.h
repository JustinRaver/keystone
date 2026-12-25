// The film and the fall: camera, light, state of the work and forces for every moment.
#pragma once
#include "fall.h"
struct Moment {
  double clock = 0;
  View view;
  Weather weather;
  float work = 2, flight = .011f, ev = 0, neutral = .42f, adapt = .08f, fade = 1;
  int shot = 0;
  float title = 0, end = 0, said = 0;
  const char* caption = "";
  float xray = 0, front = -100, gain = 1, sliceX = 0, sliceW = 1e4f, rest = 1;  // the view of the forces
  // the sound of the organ made visible: metres that it runs in one second of the film
  float ripples = 0;
  Open open;  // the church opened, for the title
  // time in the recorded fall; -1000: the church stands
  float fall = -1000;
};
struct Key {
  float u;
  f3 eye, at;
  float fov;
};
struct Shot {
  double t0;
  const char* name;
  std::vector<Key> path;
  std::function<void(Moment&, float u, double t)> set;
};
struct Film {
  std::vector<Shot> shot;
  double length = 0, fadeIn = 2.5, fadeOut = 3;
  std::function<void(Moment&, double)> all;
  int shots() const { return (int)shot.size(); }
  double start(int k) const { return k < shots() ? shot[k].t0 : length; }
  const char* name(int k) const { return shot[k].name; }
  Moment at(double t) const;
};
const float RIPPLE = 19;  // the sound is shown 18 times slower than it is
float pitchOf(int midi);  // for the colour of a tone, 0..1
// the tones of the organ that are on their way at a moment of the music, seen at this speed in metres per second
std::vector<Renderer::Ripple> ripplesAt(double song, float speed);
const Film& theFilm();  // the building of the church, to the music
const Film& theFall();  // what happens without the flying buttresses
const Film& theDusk();  // the moving picture at the top of the web page; it runs forwards and backwards without a seam
// A live film: before each picture foresee() makes the light of the next scene ready during the last seconds of the
// present one (only when the church is complete, because the rays need its walls); meet() is called for the first
// picture of a new scene
void foresee(Renderer& R, const Film& F, const Moment& now);
void meet(Renderer& R, const Film& F, const Moment& now);
// Prepares the renderer for a moment; `before` is the moment one frame earlier
void present(Renderer& R, const Scene& s, Fall* fall, id<MTLCommandBuffer> cb, const Moment& now, const Moment& before,
             bool live = false);
