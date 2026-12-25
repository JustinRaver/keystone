// Factorization of a large symmetric matrix in blocks of 6 x 6 (one row for each stone). The building is cut in half
// again and again;
// the stones in a cut are eliminated after the two halves, so that the halves can be worked on at the same time.
#pragma once
#include "pool.h"
#include <simd/simd.h>
#include <memory>

template <class T>
class Nested {
 public:
  // place of each row; lower triangle by columns, diagonal blocks included
  Nested(const std::vector<simd_float3>& at, const std::vector<long>& cs, const std::vector<int>& ri);
  bool factor(const double* val, Pool& pool);  // blocks of 36 numbers, column by column
  void solve(double* y, Pool& pool);           // in place
  double bytes() const { return stored * sizeof(T); }
  size_t stored = 0;
  int parts = 0, depth = 0, widest = 0;

 private:
  struct Put {
    int block, row, col;
    bool turned;
  };
  // s: stones eliminated here; edge: stones of later parts that they touch; into: their places in the part above
  struct Part {
    int up = -1, level = 0, first = 0, s = 0, b = 0;
    std::vector<int> kids, own, edge, into;
    std::vector<Put> puts;
    std::vector<T> L, w;
    size_t rest = 0;
  };
  std::vector<int> build(std::vector<int> set, const std::vector<simd_float3>& at);
  std::vector<int> adjStart, adj, num, mark;
  std::vector<Part> part;
  std::vector<std::vector<int>> level;
  std::vector<T> arena[2], x;
  int n = 0, stamp = 0;
};
