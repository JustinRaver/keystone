// Plays a recorded fall: for each moment the places of the stones, the forces, the windows that are still whole, and
// the chips.
#pragma once
#include "../physics/record.h"
#include "../render/renderer.h"
class Fall {
 public:
  bool open(const Scene& s, const Order& o, const char* path);  // false: no recording that belongs to this building
  void ready(Renderer& R);                                      // tells the renderer which stones can move
  void show(Renderer& R, float t, float before, bool lines);    // t < 0: the buttresses are still leaving
  // moves the air and the dust on; from 0 again after a jump back. half: only the first half of the work
  void stir(Renderer& R, id<MTLCommandBuffer> cb, float from, float to, bool half = false);
  void settle(Renderer& R, float to);  // the air as it is at a moment, from the start on
  // the same for the app: never more than a few steps for one picture
  void follow(Renderer& R, id<MTLCommandBuffer> cb, float to);
  float air() const { return airAt; }   // moment up to which the air has been moved
  static constexpr float LEAVE = 1.6f;  // seconds in which they fly away
  float length() const { return rec.length(); }
  Bay bay;
  Record rec;

 private:
  struct Chip {
    float t, spin, size, land, hop;
    f3 p, v, axis;
    uint32_t place;
  };
  void chips(const Scene& s, const Order& o);
  simd_float4x4 chipAt(const Chip& c, float t) const;
  void solids(Renderer& R, float t);
  std::vector<float> base;
  std::vector<id<MTLTexture>> kept;
  bool whole = true;
  float airAt = -1, halfTo = 0, wallsAt = -1e9f;
  const Scene* scene = nullptr;
  std::vector<uint8_t> in, taken;
  std::vector<uint32_t> place, body, part;
  size_t PART = 1;
  float shown = -1e9f;
  std::vector<Chip> chip;
  std::unique_ptr<Links> links;
  struct Crown {
    float x, falls;
    uint32_t boss;
    std::vector<uint32_t> ring, chain;
  };
  std::vector<Crown> crown;
  simd_float4x4 crownAt(const Crown& c, float t, bool chain) const;
  struct Pane {
    uint32_t window;
    float breaks;
  };
  std::vector<Pane> pane;
  std::vector<simd_float4x4> now, then;
  std::vector<uint8_t> moved;
};
