// Puts the piece into the building. The room is traced again for every stage of the work, so the echo grows with the
// walls.
#pragma once
#include "renderer.h"
class Mixer {
 public:
  Mixer(const Scene& s, Renderer& r) : S(s), R(r) {}
  void render(const Song& song, Wave& l, Wave& r);
  static float workAt(double seconds);  // where the film stands in the timeline of the work
  std::vector<std::string> log;

 private:
  const Scene& S;
  Renderer& R;
};
