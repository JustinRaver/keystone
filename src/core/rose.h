// Proportions of the rose windows, shared by the mason and the glass painter. Radii are shares of the full radius.
#pragma once
#include "kit.h"
struct RoseSpec {
  int n;
  float r0, r1, r2, r3, fill, r4, q;
};
static const RoseSpec ROSE_T = {12, .17f, .30f, .52f, .795f, .985f, .925f, .045f};
static const RoseSpec ROSE_W = {16, .15f, .30f, .56f, .820f, .985f, .940f, .034f};
void roseWindow(Builder& b, f2 c, float R, float z, const RoseSpec& S, int tex, float open);
void portal(Builder& b, float u, float hw, int n, float ys, float w1, bool figures, int seedKind);
