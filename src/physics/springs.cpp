#include "springs.h"
#include <algorithm>
#include <chrono>
#include <cstring>
static double now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

template <class T>
Springs<T>::Springs(const Bay& B, Pool& p, double E) : pool(p) {
  const size_t N = B.body.size(), m = B.joint.size();
  bed.resize(m);
  first.assign(N + 1, 0);
  row.assign(N, -1);
  for (size_t j = 0; j < m; j++) {
    const Joint& g = B.joint[j];
    Spring& s = bed[j];
    memset((void*)&s, 0, sizeof s);
    s.a = g.a;
    s.b = g.b;
    s.n = simd_double(g.n);
    s.u = simd_double(g.u);
    s.v = simd_double(g.v);
    s.hu = g.hu;
    s.hv = g.hv;
    s.mu = g.mu;
    s.spin = .4 * (g.hu + g.hv);
    s.hold = g.pull / 4;
    s.shear = g.shear;
    s.rA = simd_double(g.p) - (g.a ? simd_double(B.body[g.a].c) : d3{0, 0, 0});
    s.rB = simd_double(g.p) - simd_double(B.body[g.b].c);
    double L = .3;
    if (g.a) L = fabs(simd_dot(B.body[g.b].c - B.body[g.a].c, g.n));
    L = std::max(L, .15);
    double k = E * g.area / L;
    s.kn = k / 4;
    s.ks = g.mu > 0 ? .4 * k : 1e-6 * k;
    s.kt = s.ks * (s.hu * s.hu + s.hv * s.hv) / 3 + 1e-9 * k;
    first[g.a + 1]++;
    first[g.b + 1]++;
  }
  for (size_t i = 0; i < N; i++) first[i + 1] += first[i];
  item.resize(first[N]);
  {
    std::vector<uint32_t> at(first.begin(), first.end() - 1);
    for (size_t j = 0; j < m; j++) {
      item[at[bed[j].a]++] = (uint32_t)j;
      item[at[bed[j].b]++] = (uint32_t)j;
    }
  }
  for (size_t i = 1; i < N; i++)
    if (!B.body[i].fixed) {
      row[i] = n++;
      stone.push_back((uint32_t)i);
    }
  y.assign((size_t)n * 6, 0);
  // Lower triangle: one block for each pair of stones that share a bed
  std::vector<std::array<int, 3>> pair;
  pair.reserve(m);
  for (size_t j = 0; j < m; j++) {
    int a = row[bed[j].a], b = row[bed[j].b];
    if (a >= 0 && b >= 0) pair.push_back({std::min(a, b), std::max(a, b), (int)j});
  }
  std::sort(pair.begin(), pair.end());
  size_t q = 0;
  group.push_back(0);
  for (int c = 0; c < n; c++) {
    cs.push_back((long)ri.size());
    diag.push_back((int)ri.size());
    ri.push_back(c);
    group.push_back((int)member.size());
    while (q < pair.size() && pair[q][0] == c) {
      int r = pair[q][1];
      ri.push_back(r);
      while (q < pair.size() && pair[q][0] == c && pair[q][1] == r) member.push_back(pair[q++][2]);
      group.push_back((int)member.size());
    }
  }
  cs.push_back((long)ri.size());
  val.resize(ri.size() * 36);
  std::vector<f3> where;
  for (uint32_t i : stone) where.push_back(B.body[i].c);
  cut.reset(new Nested<T>(where, cs, ri));
}
template <class T>
void Springs<T>::start(double sg) {
  Spring* S = bed.data();
  pool.run((int)bed.size(), 256, [&](int s0, int e0) {
    for (int j = s0; j < e0; j++) {
      Spring& s = S[j];
      if (s.open) continue;
      double a[7];
      for (int k = 0; k < 7; k++) a[k] = sg * (s.z[k] - s.w[k]) - s.k(k) * s.e[k];
      carry(s, a);
    }
  });
}
template <class T>
typename Springs<T>::Step Springs<T>::round(const double* load, double sg, double over) {
  Spring* S = bed.data();
  double* Y = y.data();
  const double all = 1 / (1 + sg);
  pool.run(n, 128, [&](int s0, int e0) {
    for (int c = s0; c < e0; c++) {
      uint32_t i = stone[c];
      const double* L = load + 6 * (size_t)c;
      d3 F = {L[0], L[1], L[2]}, M = {L[3], L[4], L[5]};
      for (uint32_t t = first[i]; t < first[i + 1]; t++) {
        const Spring& s = S[item[t]];
        if (s.open) continue;
        if (s.b == i) {
          F += s.P;
          M += simd_cross(s.rB, s.P) + s.H;
        } else {
          F -= s.P;
          M -= simd_cross(s.rA, s.P) + s.H;
        }
      }
      double* y6 = Y + 6 * (size_t)c;
      for (int k = 0; k < 3; k++) {
        y6[k] = F[k];
        y6[3 + k] = M[k];
      }
    }
  });
  // each 128 beds have a sum of their own, so that the total does not depend on the order of the threads
  double t0 = now();
  cut->solve(Y, pool);
  tSolve += now() - t0;
  part.assign(bed.size() / 128 + 1, {0, 0});
  Step* PS = part.data();
  pool.run((int)bed.size(), 128, [&](int s0, int e0) {
    for (int from = s0; from < e0; from += 128) {
      Step sum{0, 0};
      for (int j = from; j < std::min(e0, from + 128); j++) {
        Spring& s = S[j];
        if (s.open) continue;
        int a = row[s.a], b = row[s.b];
        auto part = [&](int r, int k) {
          const double* p = Y + 6 * (size_t)r + k;
          return r < 0 ? d3{0, 0, 0} : d3{p[0], p[1], p[2]};
        };
        d3 wa = part(a, 3), wb = part(b, 3), d = part(b, 0) + simd_cross(wb, s.rB) - part(a, 0) - simd_cross(wa, s.rA);
        double D[7], q[7], z[7], N = 0;
        strain(s, d, wb - wa, D);
        for (int k = 0; k < 7; k++) {
          double f = (sg * (s.z[k] - s.w[k]) - s.k(k) * (s.e[k] + D[k])) * all;
          q[k] = over * f + (1 - over) * s.z[k] + s.w[k];
        }
        for (int k = 0; k < 4; k++) {
          z[k] = std::max(q[k], -s.hold);
          N += z[k];
        }
        double cap = s.mu * std::max(0., N) + s.shear, l = sqrt(q[4] * q[4] + q[5] * q[5]), c = l > cap ? cap / l : 1,
               tw = cap * s.spin;
        z[4] = q[4] * c;
        z[5] = q[5] * c;
        z[6] = std::max(-tw, std::min(tw, q[6]));
        double load7[7];
        for (int k = 0; k < 7; k++) {
          double ch = z[k] - s.z[k];
          if (k < 6) {
            sum.change += ch * ch;
            sum.size += z[k] * z[k];
          }
          s.w[k] = q[k] - z[k];
          s.z[k] = z[k];
          load7[k] = sg * (s.z[k] - s.w[k]) - s.k(k) * s.e[k];
        }
        carry(s, load7);
      }
      PS[from / 128] = sum;
    }
  });
  Step r{0, 0};
  for (const Step& p : part) {
    r.change += p.change;
    r.size += p.size;
  }
  return r;
}
template class Springs<float>;
template class Springs<double>;
