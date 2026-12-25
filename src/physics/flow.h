// The way of the forces: inside each block, curves lead the push of one bed to the beds that take it.
#pragma once
#include "statics.h"
// kN; where in the bed it goes through (share of the half size) and how far it leans (share of the push), both in 1/127
struct Flow {
  __fp16 push;
  int8_t u, v, su, sv;
};
// from p to q; directions of the push at both ends (octahedral); kN
struct Strut {
  float p[3], q[3];
  uint32_t dp, dq;
  float push;
};
std::vector<Flow> flows(const std::vector<Bed>& f);
// the beds of each block
struct Links {
  std::vector<uint32_t> first, item;
  explicit Links(const Bay& B);
};
// place: where each block is now (none: at rest); struts that carry less than `least` kN are left out
std::vector<Strut> strutsOf(const Bay& B, const Links& L, const std::vector<Flow>& f, float least,
                            const std::vector<simd_float4x4>* place = nullptr);

struct Network {  // the finished church at rest, as the pictures need it
  uint32_t blocks = 0, beds = 0, cramps = 0, rounds = 0;
  float tonnes = 0, missing = 0;
  std::vector<Strut> strut;
  // what presses down on each stone; the stone is known by its centre
  struct Press {
    float mid[3], kN;
  };
  std::vector<Press> press;
  void weigh(const Bay& B, const std::vector<Bed>& f, const Scene& s);
  bool save(const char* path) const;
  bool load(const char* path);
};
