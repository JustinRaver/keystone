// The beds as stiff springs, and the large linear system that joins all stones. Used for stones at rest and for stones
// that move.
#pragma once
#include "blocks.h"
#include "nested.h"
typedef simd_double3 d3;

struct Spring {
  // present axes, arms from the two centres of mass, force and moment that the bed gives to block b in this round
  d3 n, u, v, rA, rB, P, H;
  double hu, hv, kn, ks, kt;  // half sizes; stiffness of one corner, of sliding, of twisting
  // forces: push at the corners (+u+v, -u+v, -u-v, +u-v), shear along u and v, twist; what the two halves of the method
  // disagree on; distance from the shape without load
  double z[7], w[7], e[7];
  double hold, shear, mu, spin;  // most pull of a corner, shear without push, friction, arm of the twist
  uint32_t a, b;
  bool open, slid;
  double k(int i) const { return i < 4 ? kn : i < 6 ? ks : kt; }
};
inline double alongU(int k, double h) { return (k == 0 || k == 3) ? h : -h; }
inline double alongV(int k, double h) { return k < 2 ? h : -h; }
inline void carry(Spring& s, const double* a) {
  double N = 0, mu = 0, mv = 0;
  for (int k = 0; k < 4; k++) {
    N += a[k];
    mu += a[k] * alongV(k, s.hv);
    mv -= a[k] * alongU(k, s.hu);
  }
  s.P = s.n * N + s.u * a[4] + s.v * a[5];
  s.H = s.u * mu + s.v * mv + s.n * a[6];
}
inline void strain(const Spring& s, d3 d, d3 t, double* D) {
  double e0 = simd_dot(d, s.n), tu = simd_dot(t, s.u), tv = simd_dot(t, s.v);
  for (int k = 0; k < 4; k++) D[k] = e0 + alongV(k, s.hv) * tu - alongU(k, s.hu) * tv;
  D[4] = simd_dot(d, s.u);
  D[5] = simd_dot(d, s.v);
  D[6] = simd_dot(t, s.n);
}

template <class T>
class Springs {  // T: precision of the factors
 public:
  Springs(const Bay& B, Pool& pool, double E);
  // row of each stone, stone of each row; beds of each stone
  std::vector<Spring> bed;
  std::vector<int> row;
  std::vector<uint32_t> stone, first, item;
  // displacements, six for each row
  int n = 0;
  std::vector<double> y;
  // inertia(i, D): adds what stone i has on the diagonal, a 6 x 6 block
  template <class F>
  bool assemble(const F& inertia);
  // One round of the splitting method: springs and outer loads (six numbers for each row, times 1 + sigma), then what
  // each bed can bear. Returns the change of the forces and their size (squares)
  struct Step {
    double change, size;
  };
  Step round(const double* load, double sigma, double over);
  void start(double sigma);  // before the first round
  std::unique_ptr<Nested<T>> cut;
  double tSolve = 0;

 private:
  Pool& pool;
  std::vector<Step> part;
  std::vector<long> cs;
  std::vector<int> ri, diag, group, member;
  std::vector<double> val;
  static void add(double* D, const Spring& s, bool rowB, bool colB);
};
template <class T>
void Springs<T>::add(double* D, const Spring& s, bool rowB, bool colB) {
  const d3 r = rowB ? s.rB : s.rA, c = colB ? s.rB : s.rA, ax[3] = {s.n, s.u, s.v}, tx[3] = {s.u, s.v, s.n};
  const double k[3] = {4 * s.kn, s.ks, s.ks}, t[3] = {4 * s.kn * s.hv * s.hv, 4 * s.kn * s.hu * s.hu, s.kt},
               sg = rowB == colB ? 1 : -1;
  for (int e = 0; e < 3; e++) {
    d3 R = simd_cross(r, ax[e]), C = simd_cross(c, ax[e]);
    for (int y = 0; y < 3; y++) {
      double cf = sg * k[e] * ax[e][y], ct = sg * k[e] * C[y], cw = sg * t[e] * tx[e][y];
      for (int x = 0; x < 3; x++) {
        D[y * 6 + x] += cf * ax[e][x];
        D[y * 6 + 3 + x] += cf * R[x];
        D[(y + 3) * 6 + x] += ct * ax[e][x];
        D[(y + 3) * 6 + 3 + x] += ct * R[x] + cw * tx[e][x];
      }
    }
  }
}
template <class T>
template <class F>
bool Springs<T>::assemble(const F& inertia) {
  double* V = val.data();
  pool.run(n, 32, [&](int s0, int e0) {
    for (int c = s0; c < e0; c++) {
      uint32_t i = stone[c];
      double* D = V + 36 * (size_t)diag[c];
      for (int k = 0; k < 36; k++) D[k] = 0;
      inertia(i, D);
      for (uint32_t t = first[i]; t < first[i + 1]; t++) {
        const Spring& s = bed[item[t]];
        if (!s.open) add(D, s, s.b == i, s.b == i);
      }
      for (long p = cs[c]; p < cs[c + 1]; p++)
        if (ri[p] != c) {
          double* O = V + 36 * p;
          for (int k = 0; k < 36; k++) O[k] = 0;
          for (int t = group[p]; t < group[p + 1]; t++) {
            const Spring& s = bed[member[t]];
            if (!s.open) {
              bool colB = row[s.b] == c;
              add(O, s, !colB, colB);
            }
          }
        }
    }
  });
  return cut->factor(V, pool);
}
