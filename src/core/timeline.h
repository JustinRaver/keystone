// The order in which the building is laid, and where every stone is at a moment of the work.
#pragma once
#include "kit.h"

struct Order {  // stones of each zone in laying order; then all glass; then all flames; then what was there before
  // stones of a few runs that leave together when the church is opened: all their blocks, or carved stones of nearly
  // the same height. run: the first of these runs; from, to: places in `leave`; low, high: measured from the slanting
  // front
  struct Slice {
    uint32_t run, from, to;
    float low, high;
    bool carved;
  };
  // old: it stood there before the work. cut: numbers of stones at which a fixed part may end. top: the highest stone
  // of each run and of those that leave with it
  struct Zone {
    uint32_t s0 = 0, n = 0;
    std::vector<uint32_t> cut;
    uint8_t group = 0;
    bool old = false;
    std::vector<Slice> slice;
    std::vector<float> top;
  };
  std::vector<uint32_t> ord, tri;  // stone at each place, first triangle at each place (one more entry than stones)
  std::vector<uint32_t> leave;     // places of the stones that leave when the church is opened, slice by slice
  std::vector<float> t;            // laying time at each place
  std::vector<Zone> zones;
  explicit Order(const Scene& s);
  size_t glass() const { return works; }
  size_t flames() const { return works + 1; }
  // the end of all places whose stones can move
  uint32_t end() const { return zones[flames()].s0 + zones[flames()].n; }

 private:
  size_t works;  // number of zones in which stones are laid
};
// Puts the triangles and the corners of the scene into this order
void arrange(Scene& s, const Order& o);
// The church opened, for the title: it stands below a slanting front, and above the front every stone hangs in the air,
// the higher the further from its place. When the front goes down, the stones leave
// front: its height at the crossing; clock: seconds, for the slow turning of the stones
struct Open {
  float front = 1e3f, clock = 0;
};
inline float above(const Open& a, f3 p) { return p.y + .35f * p.x - a.front; }
// place: index in Order::ord
struct Mover {
  uint32_t place;
  simd_float4x4 now, before;
};
struct Stand {  // what the renderer shows
  bool finished = true;
  std::vector<uint16_t> parts;  // for each zone: how many cuts stand
  // steady: ends of the groups at the start of the list that hold the same stones in every picture; jump: they are far
  // from where they were
  std::vector<Mover> movers;
  std::vector<uint32_t> steady;
  bool jump = false;
  // for windows and candles
  float time = 1;
  Open open;
  bool coarse = false;  // moving blocks show only their large faces
};
simd_float4x4 inFlight(const Stone& q, float u);  // u 0..1; 1: in place
// Stones that arrive at T, each on its way for the last `flight` of the timeline. T0 and flight0 describe the frame
// before.
void standAt(const Scene& s, const Order& o, float T, float flight, float T0, float flight0, Stand& out);
// live: with few triangles, for a picture that must be ready in time: carved stones do not fly, they vanish close above
// the front
void openAt(const Scene& s, const Order& o, const Open& now, const Open& before, bool live, Stand& out);
