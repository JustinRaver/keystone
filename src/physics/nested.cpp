#include "nested.h"
#define ACCELERATE_NEW_LAPACK
#include <Accelerate/Accelerate.h>
#include <algorithm>
#include <cmath>
#include <cstring>

// Plain vector code: the matrix unit behind the library's versions is shared by six cores, and all of them want it at
// once
template <class T>
struct Wide {
  typedef T V __attribute__((ext_vector_type(8)));
  typedef T P __attribute__((ext_vector_type(8), aligned(4)));
};
template <class T>
static inline typename Wide<T>::V get(const T* p) {
  return *(const typename Wide<T>::P*)p;
}
template <class T>
static void addColumns(const T* A, int stride, int m, int n, const T* x, T* y) {  // y -= A x
  int c = 0;
  for (; c + 8 <= n; c += 8) {
    const T* a[8];
    T v[8];
    for (int k = 0; k < 8; k++) {
      a[k] = A + (size_t)stride * (c + k);
      v[k] = x[c + k];
    }
    int r = 0;
    for (; r + 8 <= m; r += 8) {
      auto t = get(y + r);
      for (int k = 0; k < 8; k++) t -= get(a[k] + r) * v[k];
      *(typename Wide<T>::P*)(y + r) = t;
    }
    for (; r < m; r++) {
      T t = y[r];
      for (int k = 0; k < 8; k++) t -= a[k][r] * v[k];
      y[r] = t;
    }
  }
  for (; c < n; c++) {
    const T *a = A + (size_t)stride * c, v = x[c];
    for (int r = 0; r < m; r++) y[r] -= a[r] * v;
  }
}
template <class T>
static void takeRows(const T* A, int stride, int m, int n, const T* x, T* y) {  // y -= A' x
  int c = 0;
  for (; c + 4 <= n; c += 4) {
    const T* a[4];
    typename Wide<T>::V s0[4] = {}, s1[4] = {};
    for (int k = 0; k < 4; k++) a[k] = A + (size_t)stride * (c + k);
    int r = 0;
    for (; r + 16 <= m; r += 16) {
      auto x0 = get(x + r), x1 = get(x + r + 8);
      for (int k = 0; k < 4; k++) {
        s0[k] += get(a[k] + r) * x0;
        s1[k] += get(a[k] + r + 8) * x1;
      }
    }
    for (int k = 0; k < 4; k++) {
      auto q8 = s0[k] + s1[k];
      T t = 0;
      for (int e = 0; e < 8; e++) t += q8[e];
      for (int q = r; q < m; q++) t += a[k][q] * x[q];
      y[c + k] -= t;
    }
  }
  for (; c < n; c++) {
    const T* a = A + (size_t)stride * c;
    T t = 0;
    for (int r = 0; r < m; r++) t += a[r] * x[r];
    y[c] -= t;
  }
}
template <class T>
static void lower(const T* L, int stride, int n, const T* x, T* y) {  // y = -L x, L lower triangle
  memset(y, 0, n * sizeof(T));
  for (int c = 0; c < n; c += 8) {
    int e = std::min(n, c + 8);
    for (int k = c; k < e; k++) {
      const T* a = L + (size_t)stride * k;
      for (int r = k; r < e; r++) y[r] -= a[r] * x[k];
    }
    if (e < n) addColumns(L + (size_t)stride * c + e, stride, n - e, e - c, x + c, y + e);
  }
}
template <class T>
static void upper(const T* L, int stride, int n, const T* x, T* y) {  // y = -L' x
  memset(y, 0, n * sizeof(T));
  for (int c = 0; c < n; c += 8) {
    int e = std::min(n, c + 8);
    for (int k = c; k < e; k++) {
      const T* a = L + (size_t)stride * k;
      for (int r = k; r < e; r++) y[k] -= a[r] * x[r];
    }
    if (e < n) takeRows(L + (size_t)stride * c + e, stride, n - e, e - c, x + e, y + c);
  }
}
typedef __LAPACK_int Int;
static void triangle(Int n, float* a, Int ld, Int* bad) { spotrf_("L", &n, a, &ld, bad); }
static void triangle(Int n, double* a, Int ld, Int* bad) { dpotrf_("L", &n, a, &ld, bad); }
static void invert(Int n, float* a, Int ld, Int* bad) { strtri_("L", "N", &n, a, &ld, bad); }
static void invert(Int n, double* a, Int ld, Int* bad) { dtrtri_("L", "N", &n, a, &ld, bad); }
static void below(int m, int n, const float* a, int ld, float* b) {
  cblas_strsm(CblasColMajor, CblasRight, CblasLower, CblasTrans, CblasNonUnit, m, n, 1, a, ld, b, ld);
}
static void below(int m, int n, const double* a, int ld, double* b) {
  cblas_dtrsm(CblasColMajor, CblasRight, CblasLower, CblasTrans, CblasNonUnit, m, n, 1, a, ld, b, ld);
}
static void square(int n, int k, const float* a, int ld, float* c) {
  cblas_ssyrk(CblasColMajor, CblasLower, CblasNoTrans, n, k, -1, a, ld, 1, c, n);
}
static void square(int n, int k, const double* a, int ld, double* c) {
  cblas_dsyrk(CblasColMajor, CblasLower, CblasNoTrans, n, k, -1, a, ld, 1, c, n);
}

template <class T>
std::vector<int> Nested<T>::build(std::vector<int> set, const std::vector<simd_float3>& at) {
  auto leaf = [&]() {
    if (set.empty()) return std::vector<int>{};
    Part p;
    p.own = std::move(set);
    part.push_back(std::move(p));
    return std::vector<int>{(int)part.size() - 1};
  };
  if (set.size() <= 16) return leaf();
  // Try cuts across all three axes and take the one with the fewest stones in it
  int inSet = ++stamp;
  for (int v : set) mark[v] = inSet;
  std::vector<std::pair<float, int>> key(set.size()), best;
  size_t bestCut = 0;
  float cost = 1e30f;
  for (int ax = 0; ax < 3; ax++) {
    for (size_t i = 0; i < set.size(); i++) key[i] = {at[set[i]][ax], set[i]};
    std::sort(key.begin(), key.end());
    std::vector<int> rank(0);
    static thread_local std::vector<int> pos;
    pos.resize(n);
    for (size_t i = 0; i < key.size(); i++) pos[key[i].second] = (int)i;
    // for each cut position: how many stones before it touch one after it
    std::vector<int> d(key.size() + 1, 0);
    for (size_t i = 0; i < key.size(); i++) {
      int far = (int)i;
      for (int e = adjStart[key[i].second]; e < adjStart[key[i].second + 1]; e++)
        if (mark[adj[e]] == inSet) far = std::max(far, pos[adj[e]]);
      d[i + 1]++;
      d[far + 1 <= (int)key.size() ? far + 1 : (int)key.size()]--;
    }
    int run = 0;
    for (size_t c = 1; c < key.size(); c++) {
      run += d[c];
      float f = (float)c / key.size();
      if (f < .25f || f > .75f) continue;
      float k = run * (1 + 1.5f * fabsf(f - .5f)) + .01f * fabsf(f - .5f);
      if (k < cost) {
        cost = k;
        best = key;
        bestCut = c;
      }
    }
  }
  if (cost > .45f * set.size()) return leaf();
  std::vector<int> lo, hi, cut;
  int low = ++stamp;
  for (size_t i = 0; i < bestCut; i++) mark[best[i].second] = low;
  int high = ++stamp;
  for (size_t i = bestCut; i < best.size(); i++) mark[best[i].second] = high;
  for (size_t i = 0; i < bestCut; i++) {
    int v = best[i].second;
    bool touch = false;
    for (int e = adjStart[v]; e < adjStart[v + 1] && !touch; e++) touch = mark[adj[e]] == high;
    (touch ? cut : lo).push_back(v);
  }
  for (size_t i = bestCut; i < best.size(); i++) hi.push_back(best[i].second);
  std::vector<int> a = build(std::move(lo), at), b = build(std::move(hi), at);
  a.insert(a.end(), b.begin(), b.end());
  if (cut.empty()) return a;
  Part p;
  p.own = std::move(cut);
  p.kids = a;
  part.push_back(std::move(p));
  return {(int)part.size() - 1};
}
template <class T>
Nested<T>::Nested(const std::vector<simd_float3>& at, const std::vector<long>& cs, const std::vector<int>& ri)
    : n((int)at.size()) {
  std::vector<int> deg(n + 1, 0);
  for (int c = 0; c < n; c++)
    for (long p = cs[c]; p < cs[c + 1]; p++)
      if (ri[p] != c) {
        deg[c]++;
        deg[ri[p]]++;
      }
  adjStart.assign(n + 1, 0);
  for (int i = 0; i < n; i++) adjStart[i + 1] = adjStart[i] + deg[i];
  adj.resize(adjStart[n]);
  std::vector<int> f(adjStart.begin(), adjStart.end() - 1);
  for (int c = 0; c < n; c++)
    for (long p = cs[c]; p < cs[c + 1]; p++)
      if (ri[p] != c) {
        adj[f[c]++] = ri[p];
        adj[f[ri[p]]++] = c;
      }
  mark.assign(n, 0);
  std::vector<int> all(n);
  for (int i = 0; i < n; i++) all[i] = i;
  std::vector<int> roots = build(std::move(all), at);
  num.assign(n, 0);
  int next = 0;
  std::vector<int> owner(n);
  auto visit = [&](auto&& self, int t, int up, int lev) -> void {
    part[t].up = up;
    part[t].level = lev;
    if ((int)level.size() <= lev) level.resize(lev + 1);
    level[lev].push_back(t);
    for (int k : part[t].kids) self(self, k, t, lev + 1);
    Part& p = part[t];
    p.s = (int)p.own.size();
    p.first = next;
    for (int v : p.own) {
      num[v] = next++;
      owner[num[v]] = t;
    }
  };
  for (int r : roots) visit(visit, r, -1, 0);
  depth = (int)level.size();
  parts = (int)part.size();
  for (int lev = depth - 1; lev >= 0; lev--)
    for (int t : level[lev]) {
      Part& p = part[t];
      std::vector<int> e;
      for (int v : p.own)
        for (int k = adjStart[v]; k < adjStart[v + 1]; k++)
          if (num[adj[k]] >= p.first + p.s) e.push_back(num[adj[k]]);
      for (int k : p.kids)
        for (int q : part[k].edge)
          if (q >= p.first + p.s) e.push_back(q);
      std::sort(e.begin(), e.end());
      e.erase(std::unique(e.begin(), e.end()), e.end());
      p.edge = e;
      p.b = (int)e.size();
      for (int k : p.kids)
        for (int q : part[k].edge)
          part[k].into.push_back(q < p.first + p.s ? q - p.first
                                                   : p.s + (int)(std::lower_bound(e.begin(), e.end(), q) - e.begin()));
      p.L.resize((size_t)36 * (p.s + p.b) * p.s);
      p.w.resize(6 * p.b);
      stored += p.L.size();
      widest = std::max(widest, p.s + p.b);
    }
  size_t need[2] = {};
  for (int lev = 0; lev < depth; lev++) {
    size_t sum = 0;
    for (int t : level[lev]) {
      part[t].rest = sum;
      sum += (size_t)36 * part[t].b * part[t].b;
    }
    need[lev & 1] = std::max(need[lev & 1], sum);
  }
  arena[0].resize(need[0]);
  arena[1].resize(need[1]);
  x.resize(6 * n);
  for (int c = 0; c < n; c++)
    for (long q = cs[c]; q < cs[c + 1]; q++) {
      int a = num[ri[q]], b = num[c];
      bool turned = a < b;
      if (turned) std::swap(a, b);
      Part& p = part[owner[b]];
      p.puts.push_back({(int)q,
                        a < p.first + p.s
                            ? a - p.first
                            : p.s + (int)(std::lower_bound(p.edge.begin(), p.edge.end(), a) - p.edge.begin()),
                        b - p.first, turned});
    }
}
template <class T>
bool Nested<T>::factor(const double* val, Pool& pool) {
  std::atomic<bool> ok{true};
  for (int lev = depth - 1; lev >= 0; lev--) {
    const auto& list = level[lev];
    T *mine = arena[lev & 1].data(), *under = arena[(lev + 1) & 1].data();
    auto work = [&](int s0, int e0) {
      for (int q = s0; q < e0; q++) {
        Part& p = part[list[q]];
        const int N = 6 * (p.s + p.b), S = 6 * p.s, R = 6 * p.b;
        T *L = p.L.data(), *U = mine + p.rest;
        memset(L, 0, p.L.size() * sizeof(T));
        memset(U, 0, (size_t)R * R * sizeof(T));
        for (const Put& g : p.puts) {
          const double* v = val + 36 * (size_t)g.block;
          T* d = L + (size_t)N * 6 * g.col + 6 * g.row;
          if (g.turned)
            for (int c = 0; c < 6; c++)
              for (int r = 0; r < 6; r++) d[(size_t)N * c + r] = (T)v[r * 6 + c];
          else
            for (int c = 0; c < 6; c++)
              for (int r = 0; r < 6; r++) d[(size_t)N * c + r] = (T)v[c * 6 + r];
        }
        for (int k : p.kids) {
          const Part& a = part[k];
          const T* V = under + a.rest;
          const int M = 6 * a.b;
          for (int c = 0; c < a.b; c++) {
            int C = a.into[c];
            for (int cc = 0; cc < 6; cc++) {
              const T* from = V + (size_t)M * (6 * c + cc);
              T* to = C < p.s ? L + (size_t)N * (6 * C + cc) : U + (size_t)R * (6 * (C - p.s) + cc) - 6 * p.s;
              for (int r = c; r < a.b; r++) {
                const T* f = from + 6 * r;
                T* t = to + 6 * a.into[r];
                for (int rr = 0; rr < 6; rr++) t[rr] += f[rr];
              }
            }
          }
        }
        if (!S) continue;
        Int info = 0;
        triangle(S, L, N, &info);
        if (info) {
          ok = false;
          continue;
        }
        if (R) {
          below(R, S, L, N, L + S);
          square(R, S, L + S, N, U);
        }
        // the inverse of the small triangle, so that solving is a multiplication
        invert(S, L, N, &info);
      }
    };
    pool.run((int)list.size(), 1, work);
  }
  return ok;
}
template <class T>
void Nested<T>::solve(double* y, Pool& pool) {
  T* X = x.data();
  pool.run(n, 512, [&](int s, int e) {
    for (int i = s; i < e; i++)
      for (int k = 0; k < 6; k++) X[6 * num[i] + k] = (T)y[6 * i + k];
  });
  for (int lev = depth - 1; lev >= 0; lev--) {
    const auto& list = level[lev];
    pool.run((int)list.size(), 1, [&](int s0, int e0) {
      std::vector<T> t;
      for (int q = s0; q < e0; q++) {
        Part& p = part[list[q]];
        const int N = 6 * (p.s + p.b), S = 6 * p.s, R = 6 * p.b;
        T *xs = X + 6 * p.first, *w = p.w.data();
        memset(w, 0, R * sizeof(T));
        for (int k : p.kids) {
          const Part& a = part[k];
          const T* v = a.w.data();
          for (int c = 0; c < a.b; c++) {
            int C = a.into[c];
            T* to = C < p.s ? xs + 6 * C : w + 6 * (C - p.s);
            for (int r = 0; r < 6; r++) to[r] += v[6 * c + r];
          }
        }
        t.resize(S);
        lower(p.L.data(), N, S, xs, t.data());
        for (int r = 0; r < S; r++) xs[r] = -t[r];
        if (R) addColumns(p.L.data() + S, N, R, S, xs, w);
      }
    });
  }
  for (int lev = 0; lev < depth; lev++) {
    const auto& list = level[lev];
    pool.run((int)list.size(), 1, [&](int s0, int e0) {
      std::vector<T> t;
      for (int q = s0; q < e0; q++) {
        Part& p = part[list[q]];
        const int N = 6 * (p.s + p.b), S = 6 * p.s, R = 6 * p.b;
        T *xs = X + 6 * p.first, *w = p.w.data();
        for (int c = 0; c < p.b; c++)
          for (int r = 0; r < 6; r++) w[6 * c + r] = X[6 * p.edge[c] + r];
        if (R) takeRows(p.L.data() + S, N, R, S, w, xs);
        t.resize(S);
        upper(p.L.data(), N, S, xs, t.data());
        for (int r = 0; r < S; r++) xs[r] = -t[r];
      }
    });
  }
  pool.run(n, 512, [&](int s, int e) {
    for (int i = s; i < e; i++)
      for (int k = 0; k < 6; k++) y[6 * i + k] = X[6 * num[i] + k];
  });
}
template class Nested<float>;
template class Nested<double>;
