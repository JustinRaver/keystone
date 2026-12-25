// Data shared by the CPU side and the Metal shaders.
#pragma once
#include <simd/simd.h>
#ifdef __METAL_VERSION__
#define PF3 packed_float3
#else
#include <stdint.h>
typedef uint32_t uint;
struct PF3_ {
  float x, y, z;
};
#define PF3 PF3_
#endif

#define MASK_SOLID 1
#define MASK_GLASS 2
#define MASK_FLAME 4

#define F_ACCUM 1  // plain averaging for offline stills
#define F_CHIPS 2  // small flying chips go around the noise filter

// user id of a structure that holds stones on their way, plus the place of its first stone in their list: its triangles
// hold numbers inside the structure, so it stays valid when the list before it changes
#define INST_DYN 1000000u
// Light grid: 2 m cells that cover the inside of the building
#define GRID_X 60
#define GRID_Y 21
#define GRID_Z 25
#define GRID_CELL 2.0f
#define GRID_O simd_make_float3_(-73.0f, -0.6f, -25.0f)
// Stored light: half metre cells, six directions
#define NEAR 0.05f  // the depth of a point is NEAR / distance
#define CACHE_X 256
#define CACHE_Y 144
#define CACHE_Z 108
#define CACHE_CELL 0.5f
#define CACHE_O simd_make_float3_(-78.0f, -0.55f, -27.0f)
// Air: cells along the view
#define FOG_W 176
#define FOG_H 99
#define FOG_D 112
#define FOG_NEAR 0.6f
#define FOG_FAR 150.0f
// Dust of a fall: air in cells of 0.3 m round the three bays
#define DUST_X 192
#define DUST_Y 136
#define DUST_Z 136
#define DUST_CELL 0.3f
#define DUST_O simd_make_float3_(-58.2f, -0.3f, -20.4f)
#ifdef __METAL_VERSION__
#define simd_make_float3_ float3
#else
#define simd_make_float3_ simd_make_float3
#endif

struct FrameU {
  simd_float4x4 viewProj, prevViewProj, view, proj;
  simd_float3 cam, camX, camY, camZ;  // camX and camY span the half image at distance 1
  simd_float3 sunDir, sunE;           // towards the key light (sun or moon), irradiance at the ground
  simd_float3 skySH[9];
  simd_float3 horizon[16];  // colour of the far air, by direction
  simd_float3 fogColor;
  simd_float2 jitter;  // pixels, -0.5..0.5
  uint w, h, frame, spp, bounces, flags;
  uint nWin, nCandle, lights, seed;  // lights, bounces: rays for each path at the first surface
  float sunCos;                      // cosine of the angular radius
  float time, fog, fogG, exposure, pixelAngle;
  float glassScatter, candleGain, wet, night, cloud, cloudTime;
  float lensRadius, focus, glassOn, xray;
  float cacheN, cacheRate, clampTo, dust;
  float mist, fogKeep, season, snow;
  // site: trodden earth round the unfinished building; eye: exposure of the picture; lightStep: the light outside,
  // compared with the picture before
  float site, eye, dustOn, lightStep;
};

struct GpuWindow {
  PF3 o;
  float open;
  PF3 u;
  float area;
  PF3 v;
  uint tex;
  // 0 while the glass is not yet fitted
  PF3 n;
  float on;
  PF3 avg;
  float pad;
};
struct GpuCandle {
  PF3 p;
  float power;
};
struct GpuPrim {
  uint n0, n1, n2, meta;
};
// back: from the present place to the place one frame ago
struct GpuInst {
  simd_float4x4 now, back;
};
// a stone on its way: rest to present, present to rest, present to one frame ago; first triangle in the scene and in
// the moving triangles; first stone of its structure
struct GpuDyn {
  simd_float4x4 now, home, back;
  uint seed, first, out, base;
};

struct DustU {
  float dt, curl, sink, decay;
};
// one curve of force inside a block; kN
struct GpuStrut {
  PF3 p, q;
  uint dp, dq;
  float push;
};
// pixel: size of a pixel at distance 1; front: the lines have run down to this height; outside the slice only `rest` of
// the light is left
struct LineU {
  simd_float4x4 viewProj;
  simd_float3 cam;
  float pixel, time, gain, radius;
  float front, haze, rest, sliceX, sliceW;
  uint parts;
};

// one turn of a sound path: where, and how far the sound has come; -1: no more
struct GpuHop {
  PF3 p;
  float len;
};
// wave: how far it has run in metres, strength, first path, pitch 0..1
struct RippleU {
  simd_float4x4 viewProj;
  simd_float3 cam;
  float pixel, radius, trail, reach, gain, w, h;
  uint steps, per, total;
  simd_float4 wave[24];
};

// one ray for the app: how far to the next surface (-1: none), whether that is a stone on its way, and its number among
// them
struct Feeler {
  PF3 o;
  float most;
  PF3 d;
  float hit;
  uint moves, mask, ask, stone;
};

// the last picture before a restart of the noise filter
struct HoldU {
  simd_float4x4 viewProj;
  float keep;
  uint follow;
  float pad[2];
};
struct PostU {
  float exposure, bloom, vignette, grain;
  uint frame, w, h;
  float fade;
  float contrast, saturation, warmth, sharpen;
  simd_float3 balance;
  float shoulder;
  simd_int2 wordsAt;
  float words;
};
#define SKY_ROWS 64
#define METER_ROWS 96
struct WordsU {
  simd_float2 at, size;
};
// every: how many pictures it takes until each light has been asked once
struct GridU {
  uint stride, phase, rays;
  float keep;
  uint every;
};
