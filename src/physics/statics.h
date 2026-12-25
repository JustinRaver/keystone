// Forces that keep every block still, with beds that push but hardly pull, and friction.
#pragma once
#include "blocks.h"
#include <array>
// N: push at the four corners (+u+v, -u+v, -u-v, +u-v), shear along u and v, twist round n (Nm); all on block b
typedef std::array<float, 7> Bed;
struct Balance {
  std::vector<Bed> f;
  int rounds = 0;
  double seconds = 0, factor = 0;
  double missing = 0;  // sum of the unbalanced forces, as a share of the whole weight
  double worst = 0;    // the largest unbalanced force on one block, as a share of its own weight
  double weight = 0, ground = 0;
  std::vector<float> loose;  // for each body: unbalanced force, N
};
Balance balance(const Bay& B, int rounds, float goal, const Balance* start = nullptr, bool print = false);
// Balance of a bay; where the stones alone cannot hold a piece, its beds get iron cramps, and the search goes on.
// Returns the number of cramped beds in `cramps`.
Balance balanceWithCramps(Bay& B, int& cramps, bool print = false, int rounds = 600);
