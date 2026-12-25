// A recorded fall: places of the stones for each 1/60 s, forces in the beds, and all impacts. The film and the app play
// it back.
#pragma once
#include "collapse.h"
#include "flow.h"
#include <cstdio>
struct Knock {
  float t;
  f3 p;
  float energy, mass;
};
struct Crack {
  float t;
  uint32_t bed;
};
struct Record {
  struct Pose {
    float p[3];
    int16_t q[4];
  };
  // only the blocks that have moved since they were last noted
  struct Frame {
    std::vector<uint32_t> id;
    std::vector<Pose> pose;
  };
  static constexpr int EVERY = 4;  // forces are kept for each fourth frame
  // still: the forces before anything was taken away
  float x0 = 0, x1 = 0, cell = 0;
  uint32_t bodies = 0, beds = 0;
  std::vector<uint32_t> taken;
  std::vector<Frame> frame;
  std::vector<Flow> still;
  std::vector<std::vector<Flow>> flow;
  std::vector<Knock> knock;
  std::vector<Crack> crack;
  void add(const Collapse& C, const Bay& B);  // one more frame
  bool save(const char* path) const;
  bool load(const char* path);
  // while recording: beds whose crack is noted, places that were noted last
  std::vector<uint8_t> seen;
  std::vector<Pose> last;
  float length() const { return frame.size() / 60.f; }
  void sort();  // after loading: a track of its own for each block
  // places at time t: one matrix for each body that has moved
  void at(float t, const Bay& B, std::vector<simd_float4x4>& place, std::vector<uint8_t>& moved) const;
  std::vector<Flow> flowAt(float t) const;  // forces in all beds at time t
 private:
  struct Step {
    uint32_t frame;
    Pose pose;
  };
  std::vector<uint32_t> first;
  std::vector<Step> track;
};
