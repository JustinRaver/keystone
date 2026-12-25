// The stones of a few bays as rigid blocks, and the beds between them. Both are measured from the same meshes that are
// drawn.
#pragma once
#include "../core/kit.h"

// centre, axes and half sizes at rest
struct Box {
  f3 c, x, y, z, h;
  uint32_t body;
};
struct Body {
  // centre of mass (m), kg, inertia round it (world axes, at rest)
  f3 c;
  float mass = 0;
  simd_float3x3 I;
  uint32_t box0 = 0, boxN = 0, stone0 = 0, stoneN = 0;
  uint8_t kind = 0;
  bool fixed = false;
};
struct Joint {  // the bed between two blocks
  // centre, normal from a to b, axes in the bed
  uint32_t a, b;
  f3 p, n, u, v;
  float hu, hv, area;     // half sizes of the equivalent rectangle, m2
  float pull, shear, mu;  // what mortar, pegs or hooks can hold (N), friction
};
struct Bay {
  float x0, x1;            // the part of the nave that is free; its ends are planes of symmetry
  std::vector<Body> body;  // body 0: the ground and the rest of the building
  std::vector<Joint> joint;
  std::vector<Box> box;
  std::vector<uint32_t> stone;  // stones of the scene, body by body
  std::vector<uint32_t> gone;   // stones that are taken away for this (pilgrims, flames)
  // the candle crowns: too light to matter for the masonry, they fall when the vault above them opens
  std::vector<uint32_t> crown;
  std::vector<std::string> log;
};
Bay cutBay(const Scene& s, float x0, float x1, float cell = .085f);
// the whole church: walls, vaults, transepts, choir, west front and towers
Bay cutAll(const Scene& s, float cell = .085f);
