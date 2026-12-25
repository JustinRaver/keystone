// Dust and moving air round a fall.
#pragma once
#import <Metal/Metal.h>
#include "../core/kit.h"
#include "shared.h"
#include <functional>
// place and speed; radius; how strongly the air follows (0..1); dust added (1/m); air pressed out (1/s)
struct Puff {
  f3 p, v;
  float r, pull, dust, blow;
};
class Dust {
 public:
  Dust(id<MTLDevice> d, std::function<id<MTLComputePipelineState>(NSString*)> pso);
  void clear() {
    fresh = true;
    open = 0;
  }
  void walls(const std::vector<float>& solid);  // share of stone in each cell
  void step(id<MTLCommandBuffer> cb, const std::vector<Puff>& puffs, float dt);
  // For the app: one longer step (.036 s at most) in two halves of about the same cost, for two pictures
  void half(id<MTLCommandBuffer> cb, const std::vector<Puff>& puffs, float dt);
  void rest(id<MTLCommandBuffer> cb);
  bool waits() const { return open > 0; }
  id<MTLTexture> state() const { return v[0]; }
  // a copy of the air, and the way back to it
  id<MTLTexture> keep(id<MTLCommandBuffer> cb);
  void back(id<MTLCommandBuffer> cb, id<MTLTexture> kept);
  static int index(int x, int y, int z) { return (z * DUST_Y + y) * DUST_X + x; }

 private:
  // length of the step whose second half waits
  void gather(const std::vector<Puff>& puffs);
  void flow(id<MTLCommandBuffer> cb, float dt, int from, int to, int rounds);
  float open = 0;
  std::function<id<MTLComputePipelineState>(NSString*)> pso;
  id<MTLTexture> v[2], press[2], div, curl, solid;
  id<MTLBuffer> push[3], add[3];
  std::vector<uint32_t> used[3];
  int turn = 0;
  bool fresh = true;
};
