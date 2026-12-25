#include "blocks.h"
#include "../core/plan.h"
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <numeric>
#include <unordered_map>
using namespace plan;

static dispatch_queue_t Q() { return dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0); }
// volume, centre, second moments round the origin
struct Lump {
  bool open = false;
  double v = 0;
  simd_double3 c = simd_make_double3(0, 0, 0);
  simd_double3x3 S = simd_diagonal_matrix(simd_make_double3(0, 0, 0));
};
static Lump measure(const Scene& s, const Stone& q) {  // sum of the tetrahedra between a point and each triangle
  Lump L;
  simd_double3 o = simd_double(q.mid()), open = simd_make_double3(0, 0, 0);
  double skin = 0;
  for (uint32_t i = 0; i < q.in; i += 3) {
    simd_double3 p[3];
    for (int k = 0; k < 3; k++) {
      const PF3& a = s.pos[s.idx[q.i0 + i + k]];
      p[k] = simd_make_double3(a.x, a.y, a.z) - o;
    }
    simd_double3 a = simd_cross(p[1] - p[0], p[2] - p[0]) / 2;
    const Prim& N = s.prim[(q.i0 + i) / 3];
    if (simd_dot(a, simd_double(octDecode(N.n[0]) + octDecode(N.n[1]) + octDecode(N.n[2]))) < 0) {
      a = -a;
      std::swap(p[1], p[2]);
    }
    open += a;
    skin += simd_length(a);
    double v = simd_dot(p[0], simd_cross(p[1], p[2])) / 6;
    simd_double3 m = p[0] + p[1] + p[2];
    L.v += v;
    L.c += m * v / 4;
    for (int r = 0; r < 3; r++)
      for (int c = 0; c < 3; c++)
        L.S.columns[c][r] += v / 20 * (p[0][r] * p[0][c] + p[1][r] * p[1][c] + p[2][r] * p[2][c] + m[r] * m[c]);
  }
  simd_float3 d = q.hi - q.lo;
  double full = (double)d.x * d.y * d.z;
  if (L.v < 0) {
    L.v = -L.v;
    L.c = -L.c;
    L.S = simd_mul(-1.0, L.S);
  }
  if (simd_length(open) > .02 * skin || L.v < 1e-7 || L.v > 1.02 * full) {  // an open mesh: a third of its box
    L.v = full / 3;
    L.c = simd_make_double3(0, 0, 0);
    L.S = simd_diagonal_matrix(simd_make_double3(d.x * d.x, d.y * d.y, d.z * d.z) * (L.v / 12));
  } else L.c /= L.v;
  L.open = simd_length(open) > .02 * skin;
  // from the middle of the stone to the origin
  for (int r = 0; r < 3; r++)
    for (int c = 0; c < 3; c++) L.S.columns[c][r] += L.v * (o[r] * L.c[c] + L.c[r] * o[c] + o[r] * o[c]);
  L.c += o;
  return L;
}
static float density(const Stone& q) {
  switch (q.mat) {
    case M_OAK:
    case M_WOOD:
    case M_SCAFFOLD: return 750;
    case M_LEAD: return 850;
    case M_IRON:
    case M_GOLD: return 2500;
    default: return 2300;
  }
}

static void axes(const std::vector<f3>& p, f3 hint, Box& b) {
  // the smaller of two boxes: upright with the world, or turned with the points
  auto fit = [&](f3 x, f3 y, f3 z) {
    f3 lo = v3(1e9f, 1e9f, 1e9f), hi = -lo;
    for (f3 q : p) {
      f3 l = v3(simd_dot(q, x), simd_dot(q, y), simd_dot(q, z));
      lo = simd_min(lo, l);
      hi = simd_max(hi, l);
    }
    f3 m = (lo + hi) / 2;
    Box r;
    r.x = x;
    r.y = y;
    r.z = z;
    r.h = (hi - lo) / 2;
    r.c = x * m.x + y * m.y + z * m.z;
    r.body = 0;
    return r;
  };
  auto size = [](const Box& q) { return q.h.x * q.h.y * q.h.z; };
  b = fit(v3(1, 0, 0), v3(0, 1, 0), v3(0, 0, 1));
  auto tryAxes = [&](f3 y, f3 g) {
    f3 x = g - y * simd_dot(g, y);
    if (simd_length(x) < 1e-3f) return;
    x = norm(x);
    Box t = fit(x, y, simd_cross(x, y));
    if (size(t) < size(b) * .97f) b = t;
  };
  for (f3 g : {v3(1, 0, 0), v3(0, 0, 1), v3(0, 1, 0)})
    if (simd_length(hint) > .5f) tryAxes(norm(hint), g);
  // Main directions of the points
  f3 m = v3(0, 0, 0);
  for (f3 q : p) m += q / (float)p.size();
  simd_float3x3 C = simd_diagonal_matrix(v3(0, 0, 0));
  for (f3 q : p) {
    f3 d = q - m;
    for (int c = 0; c < 3; c++) C.columns[c] += d * d[c];
  }
  f3 e = norm(v3(.31f, .53f, .79f));
  for (int i = 0; i < 40; i++) e = norm(simd_mul(C, e));
  f3 k = norm(simd_cross(e, fabsf(e.y) < .9f ? v3(0, 1, 0) : v3(1, 0, 0)));
  for (int i = 0; i < 40; i++) {
    k = simd_mul(C, k);
    k = norm(k - e * simd_dot(k, e));
  }
  tryAxes(e, k);
  tryAxes(k, e);
}

Bay cutAll(const Scene& s, float H) { return cutBay(s, -1e6f, 1e6f, H); }
Bay cutBay(const Scene& s, float x0, float x1, float H) {
  // church: the whole building, without furniture
  const bool church = x1 - x0 > 1e5f;
  auto stone = [&](int g) { return g == 0 || (church && (g == 2 || g == 3)); };
  double clock = CFAbsoluteTimeGetCurrent();
  Bay B;
  B.x0 = x0;
  B.x1 = x1;
  char msg[256];
  auto say = [&](const char* f, auto... a) {
    snprintf(msg, sizeof msg, f, a...);
    B.log.push_back(msg);
  };
  // Which stones take part. 1: free, 2: belongs to the neighbours, which hold only sideways
  std::vector<uint32_t> id;
  std::vector<uint8_t> role;
  for (uint32_t i = 0; i < s.stones.size(); i++) {
    const Stone& q = s.stones[i];
    int g = s.group[q.zone];
    if (q.hi.x < x0 - .3f || q.lo.x > x1 + .3f || (!stone(g) && (church || g != 4)) || q.mat == M_GLASS ||
        q.kind == K_FLOOR || q.kind == K_LAND)
      continue;
    float x = q.mid().x;
    bool in = x > x0 && x < x1;
    if (q.mat == M_FLAME) {
      if (in) B.gone.push_back(i);
      continue;
    }
    // people, figures and the pulpit leave; the candle crowns at the two ends stay up
    if (g == 4) {
      const bool crown = q.lo.y > 7 && fabsf(q.mid().z) < 2.3f;
      if (!crown) {
        if (in) B.gone.push_back(i);
      } else if (in && x > x0 + 2 && x < x1 - 2) B.crown.push_back(i);
      continue;
    }
    id.push_back(i);
    role.push_back(in ? 1 : 2);
  }
  size_t n = id.size();
  std::vector<Lump> lump(n);
  const Scene* sp = &s;
  {
    Lump* L = lump.data();
    const uint32_t* I = id.data();
    dispatch_apply(64, Q(), ^(size_t j) {
      for (size_t i = n * j / 64; i < n * (j + 1) / 64; i++) L[i] = measure(*sp, sp->stones[I[i]]);
    });
  }
  {
    int k = 0;
    double v = 0;
    std::map<int, int> by;
    for (size_t i = 0; i < n; i++)
      if (lump[i].open) {
        k++;
        v += lump[i].v;
        by[s.stones[id[i]].kind]++;
      }
    std::string t;
    for (auto& e : by) t += " " + std::to_string(e.first) + ":" + std::to_string(e.second);
    say("open meshes %d, %.1f m3, by kind%s", k, v, t.c_str());
  }
  // Label a fine grid: large stones first, so that a small stone that is let into a large one keeps its place
  f3 O = v3(x0 - 2 * H, -.02f - 2 * H, -20.6f), E = v3(x1 + 2 * H, yRidge + 2, 20.6f);
  if (church) {
    f3 lo = v3(1e9f, 1e9f, 1e9f), hi = -lo;
    for (uint32_t i : id) {
      lo = simd_min(lo, s.stones[i].lo);
      hi = simd_max(hi, s.stones[i].hi);
    }
    O.x = lo.x - 2 * H;
    O.z = lo.z - 2 * H;
    E = hi + 3 * H;
  }
  const int X = (int)ceilf((E.x - O.x) / H), Y = (int)ceilf((E.y - (church ? O.y : 0)) / H),
            Z = (int)ceilf((E.z - O.z) / H);
  std::vector<uint32_t> grid((size_t)X * Y * Z, 0);
  uint32_t* G = grid.data();
  std::vector<uint32_t> bySize(n);
  std::iota(bySize.begin(), bySize.end(), 0);
  std::sort(bySize.begin(), bySize.end(),
            [&](uint32_t a, uint32_t b) { return lump[a].v != lump[b].v ? lump[a].v > lump[b].v : a < b; });
  {
    const uint32_t *I = id.data(), *S = bySize.data();
    const int T = 48;
    const f3 o = O;
    dispatch_apply(T, Q(), ^(size_t j) {
      int xa = X * (int)j / T, xb = X * ((int)j + 1) / T;
      std::vector<std::vector<float>> col;
      std::vector<int> used;
      for (size_t k = 0; k < n; k++) {
        const Stone& q = sp->stones[I[S[k]]];
        int i0 = std::max(xa, (int)ceilf((q.lo.x - o.x) / H - .5f)),
            i1 = std::min(xb - 1, (int)floorf((q.hi.x - o.x) / H - .5f)),
            k0 = std::max(0, (int)ceilf((q.lo.z - o.z) / H - .5f)),
            k1 = std::min(Z - 1, (int)floorf((q.hi.z - o.z) / H - .5f));
        if (i0 > i1 || k0 > k1) continue;
        int w = i1 - i0 + 1, d = k1 - k0 + 1;
        if ((int)col.size() < w * d) col.resize(w * d);
        used.clear();
        for (uint32_t t = 0; t < q.in; t += 3) {
          f3 a[3];
          for (int e = 0; e < 3; e++) {
            const PF3& p = sp->pos[sp->idx[q.i0 + t + e]];
            a[e] = v3(p.x, p.y, p.z);
          }
          float bx0 = std::min({a[0].x, a[1].x, a[2].x}), bx1 = std::max({a[0].x, a[1].x, a[2].x}),
                bz0 = std::min({a[0].z, a[1].z, a[2].z}), bz1 = std::max({a[0].z, a[1].z, a[2].z});
          int ia = std::max(i0, (int)ceilf((bx0 - o.x) / H - .5f)),
              ib = std::min(i1, (int)floorf((bx1 - o.x) / H - .5f)),
              ka = std::max(k0, (int)ceilf((bz0 - o.z) / H - .5f)),
              kb = std::min(k1, (int)floorf((bz1 - o.z) / H - .5f));
          if (ia > ib || ka > kb) continue;
          double den = (double)(a[1].x - a[0].x) * (a[2].z - a[0].z) - (double)(a[2].x - a[0].x) * (a[1].z - a[0].z);
          if (fabs(den) < 1e-12) continue;
          for (int i = ia; i <= ib; i++)
            for (int m = ka; m <= kb; m++) {
              double px = o.x + (i + .5) * H + 1.3e-5, pz = o.z + (m + .5) * H + 2.1e-5,
                     u = ((px - a[0].x) * (a[2].z - a[0].z) - (a[2].x - a[0].x) * (pz - a[0].z)) / den,
                     v = ((a[1].x - a[0].x) * (pz - a[0].z) - (px - a[0].x) * (a[1].z - a[0].z)) / den;
              if (u < 0 || v < 0 || u + v > 1) continue;
              auto& c = col[(i - i0) * d + m - k0];
              if (c.empty()) used.push_back((i - i0) * d + m - k0);
              c.push_back(a[0].y + (float)(u * (a[1].y - a[0].y) + v * (a[2].y - a[0].y)));
            }
        }
        for (int c : used) {
          auto& y = col[c];
          std::sort(y.begin(), y.end());
          int i = i0 + c / d, m = k0 + c % d;
          auto fill = [&](float a, float b) {
            int ya = (int)lroundf((a - o.y) / H), yb = (int)lroundf((b - o.y) / H);
            if (yb <= ya) yb = ya + 1;
            for (int r = std::max(0, ya); r < std::min(Y, yb); r++) G[((size_t)i * Y + r) * Z + m] = S[k] + 2;
          };
          if (y.size() % 2 == 0)
            for (size_t e = 0; e < y.size(); e += 2) fill(y[e], y[e + 1]);
          else fill(y.front(), y.back());
          y.clear();
        }
      }
      // the ground
      for (int i = xa; i < xb; i++)
        for (int r = 0; r < Y; r++)
          for (int m = 0; m < Z; m++)
            if (o.y + (r + .5f) * H < 0) G[((size_t)i * Y + r) * Z + m] = 1;
    });
  }
  // Beds: everywhere that two labels meet, also across one empty cell
  struct Patch {
    double ax = 0, ay = 0, az = 0, w = 0, x = 0, y = 0, z = 0, xx = 0, yy = 0, zz = 0, xy = 0, xz = 0, yz = 0;
    void add(const Patch& p) {
      double* a = &ax;
      const double* b = &p.ax;
      for (int i = 0; i < 13; i++) a[i] += b[i];
    }
  };
  typedef std::unordered_map<uint64_t, Patch> Map;
  const int T = 48;
  std::vector<Map> maps(T);
  Map* mp = maps.data();
  const f3 o = O;
  dispatch_apply(T, Q(), ^(size_t j) {
    Map& M = mp[j];
    int xa = X * (int)j / T, xb = X * ((int)j + 1) / T;
    uint64_t lastKey = 0;
    Patch* last = nullptr;
    const size_t st[3] = {(size_t)Y * Z, (size_t)Z, 1};
    for (int i = xa; i < xb; i++)
      for (int r = 0; r < Y; r++)
        for (int m = 0; m < Z; m++) {
          size_t at = ((size_t)i * Y + r) * Z + m;
          uint32_t a = G[at];
          if (!a) continue;
          const int e[3] = {i, r, m}, lim[3] = {X, Y, Z};
          for (int k = 0; k < 3; k++) {
            if (e[k] + 1 >= lim[k]) continue;
            uint32_t b = G[at + st[k]];
            float step = 1;
            if (!b && e[k] + 2 < lim[k]) {
              b = G[at + 2 * st[k]];
              step = 1.5f;
            }
            if (!b || b == a) continue;
            uint64_t key = a < b ? (uint64_t)a << 32 | b : (uint64_t)b << 32 | a;
            if (key != lastKey) {
              last = &M[key];
              lastKey = key;
            }
            Patch& P = *last;
            double sg = a < b ? 1 : -1;
            if (k == 0) P.ax += sg;
            else if (k == 1) P.ay += sg;
            else P.az += sg;
            double x = o.x + (i + (k == 0 ? step : .5f)) * H, y = o.y + (r + (k == 1 ? step : .5f)) * H,
                   z = o.z + (m + (k == 2 ? step : .5f)) * H;
            P.w += 1;
            P.x += x;
            P.y += y;
            P.z += z;
            P.xx += x * x;
            P.yy += y * y;
            P.zz += z * z;
            P.xy += x * y;
            P.xz += x * z;
            P.yz += y * z;
          }
        }
  });
  Map all;
  for (Map& m : maps)
    for (auto& e : m) all[e.first].add(e.second);
  maps.clear();
  std::vector<std::pair<uint64_t, Patch>> beds(all.begin(), all.end());
  std::sort(beds.begin(), beds.end(), [](auto& a, auto& b) { return a.first < b.first; });
  // Small carving goes with the block that it touches most
  std::vector<uint32_t> root(n);
  std::iota(root.begin(), root.end(), 0);
  std::function<uint32_t(uint32_t)> find = [&](uint32_t a) {
    while (root[a] != a) a = root[a] = root[root[a]];
    return a;
  };
  auto roof = [&](uint32_t k) {
    const Stone& q = s.stones[id[k]];
    return stone(s.group[q.zone]) && (q.kind == K_ROOF || q.kind == K_TIMBER) && q.mid().y > yTop - 1 &&
           !(s.group[q.zone] == 3 && fabsf(q.mid().z) > NW);
  };
  auto big = [&](uint32_t k) {
    const Stone& q = s.stones[id[k]];
    if (s.group[q.zone] == 4 || roof(k)) return false;
    return lump[k].v > (q.kind == K_TRACERY ? .02 : q.kind == K_ORNAMENT ? .03 : .008);
  };
  {
    std::map<int, uint32_t> cell;  // the roof: each pair of rafters in five pieces
    for (uint32_t k = 0; k < n; k++)
      if (roof(k) && role[k] == 1) {
        f3 c = s.stones[id[k]].mid();
        bool cross = church && fabsf(c.x) < NW, turned = cross && fabsf(c.z) > NW;
        float along = turned ? c.z : c.x, side = turned ? c.x : c.z;
        int i = (int)floorf((along - (church ? O.x : x0)) / 1.85f),
            part = fabsf(side) < 2.2f && c.y < yTop + 9 && s.stones[id[k]].mat == M_OAK
                       ? 4
                       : (side > 0) + 2 * (c.y > yTop + 7.2f),
            key = i * 8 + part + (turned ? 4000 : 0);
        // the roof over the crossing carries the fleche; the roof of the apse is one cone
        if (church && ((cross && !turned) || c.x > XC1)) key = c.x > XC1 ? 9001 : 9000;
        auto f = cell.find(key);
        if (f == cell.end()) cell[key] = k;
        else root[k] = f->second;
      }
  }
  std::vector<std::vector<std::pair<uint32_t, float>>> near(n);
  for (auto& e : beds) {
    uint32_t a = (uint32_t)(e.first >> 32), b = (uint32_t)e.first;
    if (a < 2 || b < 2) continue;
    near[a - 2].push_back({b - 2, (float)e.second.w});
    near[b - 2].push_back({a - 2, (float)e.second.w});
  }
  std::vector<uint8_t> done(n);
  for (uint32_t k = 0; k < n; k++) done[k] = big(k) || roof(k);
  int loose = 0, buried = 0;
  for (int pass = 0; pass < 24; pass++) {
    std::vector<std::pair<uint32_t, uint32_t>> join;
    for (uint32_t k = 0; k < n; k++)
      if (!done[k]) {
        float w = 0;
        uint32_t to = k;
        for (auto& e : near[k])
          if (done[e.first] && role[e.first] == role[k] &&
              s.group[s.stones[id[e.first]].zone] == s.group[s.stones[id[k]].zone] && e.second > w) {
            w = e.second;
            to = e.first;
          }
        if (to != k) join.push_back({k, to});
      }
    if (join.empty()) break;
    for (auto& e : join) {
      root[find(e.first)] = find(e.second);
      done[e.first] = 1;
    }
  }
  // crowns and figures hold together by themselves; what touches nothing goes to the nearest block
  {
    std::vector<uint32_t> rest;
    for (uint32_t k = 0; k < n; k++)
      if (!done[k]) rest.push_back(k);
    for (uint32_t k : rest)
      for (auto& e : near[k])
        if (!done[e.first] && s.stones[id[e.first]].zone == s.stones[id[k]].zone && role[e.first] == role[k])
          root[find(k)] = find(e.first);
    std::map<uint32_t, double> sum;
    for (uint32_t k : rest) sum[find(k)] += lump[k].v;
    for (uint32_t k : rest)
      if (root[k] == k && sum[k] < .02) {
        float best = 1e9f;
        uint32_t to = k;
        f3 c = s.stones[id[k]].mid();
        for (uint32_t m = 0; m < n; m++)
          if (done[m] && role[m] == role[k]) {
            const Stone& q = s.stones[id[m]];
            f3 d = simd_max(simd_max(q.lo - c, c - q.hi), v3(0, 0, 0));
            float l = simd_length(d);
            if (l < best) {
              best = l;
              to = m;
            }
          }
        if (to != k) {
          root[k] = find(to);
          loose++;
        }
      }
  }
  // what is buried in another stone, or touches nothing, joins the block at its place
  {
    std::vector<uint8_t> touch(n);
    for (auto& e : beds) {
      uint32_t a = (uint32_t)(e.first >> 32), b = (uint32_t)e.first;
      if (a >= 2) touch[a - 2] = 1;
      if (b >= 2) touch[b - 2] = 1;
    }
    for (uint32_t k = 0; k < n; k++)
      if (done[k] && !touch[k] && role[k] == 1 && stone(s.group[s.stones[id[k]].zone]) && find(k) == k) {
        const Stone& q = s.stones[id[k]];
        std::map<uint32_t, int> votes;
        for (int i = 0; i < 125; i++) {
          f3 p = q.lo + (q.hi - q.lo) * v3((i % 5 + .5f) / 5, (i / 5 % 5 + .5f) / 5, (i / 25 + .5f) / 5);
          int a = (int)floorf((p.x - O.x) / H), r = (int)floorf((p.y - O.y) / H), m = (int)floorf((p.z - O.z) / H);
          if (a < 0 || r < 0 || m < 0 || a >= X || r >= Y || m >= Z) continue;
          uint32_t g = G[((size_t)a * Y + r) * Z + m];
          if (g >= 2 && g - 2 != k && role[g - 2] == 1) votes[g - 2]++;
        }
        uint32_t to = k;
        int best = 0;
        for (auto& e : votes)
          if (e.second > best) {
            best = e.second;
            to = e.first;
          }
        if (to == k) {
          float bd = 1e9f;
          f3 c = q.mid();
          for (uint32_t m = 0; m < n; m++)
            if (m != k && touch[m] && role[m] == 1) {
              const Stone& w = s.stones[id[m]];
              float l = simd_length(simd_max(simd_max(w.lo - c, c - w.hi), v3(0, 0, 0)));
              if (l < bd) {
                bd = l;
                to = m;
              }
            }
        }
        if (find(to) != k) {
          root[k] = find(to);
          buried++;
        }
      }
  }
  for (int pass = 0; pass < 4; pass++) {
    // a stone that touches only one other, or that sits inside it, is one piece with it
    std::map<std::pair<uint32_t, uint32_t>, Patch> P;
    for (auto& e : beds) {
      uint32_t a = (uint32_t)(e.first >> 32), b = (uint32_t)e.first;
      a = a < 2 ? n : find(a - 2);
      b = b < 2 ? n : find(b - 2);
      if (a == b) continue;
      Patch p = e.second;
      if (a > b) {
        std::swap(a, b);
        p.ax = -p.ax;
        p.ay = -p.ay;
        p.az = -p.az;
      }
      P[{a, b}].add(p);
    }
    std::vector<int> count(n + 1);
    std::vector<double> all_(n + 1);
    for (auto& e : P) {
      if (e.second.w >= 3 && e.second.w * H * H >= .004f) count[e.first.first]++, count[e.first.second]++;
      all_[e.first.first] += e.second.w;
      all_[e.first.second] += e.second.w;
    }
    std::vector<double> vol(n + 1, 0);
    for (uint32_t k = 0; k < n; k++) vol[find(k)] += lump[k].v;
    int j = 0;
    for (auto& e : P) {
      uint32_t a = e.first.first, b = e.first.second;
      if (b == n || role[a] != 1 || role[b] != 1 || !stone(s.group[s.stones[id[a]].zone]) ||
          !stone(s.group[s.stones[id[b]].zone]) || roof(a) || roof(b))
        continue;
      a = find(a);
      b = find(b);
      if (a == b) continue;
      if (vol[a] > vol[b]) std::swap(a, b);
      double flat = sqrt(e.second.ax * e.second.ax + e.second.ay * e.second.ay + e.second.az * e.second.az);
      f3 sa = s.stones[id[a]].hi - s.stones[id[a]].lo;
      bool sliver = s.stones[id[a]].kind == K_WALL && std::min({sa.x, sa.y, sa.z}) < .11f && e.second.w > .3 * all_[a];
      if (count[a] == 1 || (count[b] == 1 && vol[b] < 2) || sliver ||
          (flat < .35 * e.second.w && e.second.w > .55 * all_[a])) {
        root[a] = b;
        vol[b] += vol[a];
        j++;
      }
    }
    buried += j;
    if (!j) break;
  }
  // Bodies
  std::vector<uint32_t> bodyOf(n, 0);
  B.body.push_back(Body());
  B.body[0].fixed = true;
  std::map<uint32_t, uint32_t> num;
  std::vector<std::vector<uint32_t>> member(1);
  for (uint32_t k = 0; k < n; k++)
    if (role[k] == 1) {
      uint32_t r = find(k);
      if (role[r] != 1) { continue; }
      auto f = num.find(r);
      if (f == num.end()) {
        f = num.emplace(r, (uint32_t)B.body.size()).first;
        B.body.push_back(Body());
        member.push_back({});
        B.body.back().kind = s.stones[id[r]].kind;
      }
      bodyOf[k] = f->second;
      member[f->second].push_back(k);
    }
  struct Tile {
    uint32_t body;
    f3 hint;
    float w;
  };
  std::vector<f3> face(B.body.size(), v3(0, 0, 0));
  std::vector<float> faceW(B.body.size(), 0);
  // Joints between bodies
  std::unordered_map<uint64_t, Patch> J;
  auto bodyId = [&](uint32_t label) { return label < 2 ? 0u : role[label - 2] == 1 ? bodyOf[label - 2] : 0u; };
  auto neighbour = [&](uint32_t label) { return label >= 2 && role[label - 2] == 2; };
  const uint64_t SIDE = 1ull << 62;
  for (auto& e : beds) {
    uint32_t la = (uint32_t)(e.first >> 32), lb = (uint32_t)e.first, a = bodyId(la), b = bodyId(lb);
    if (a == b) continue;
    Patch p = e.second;
    if (a > b) {
      std::swap(a, b);
      p.ax = -p.ax;
      p.ay = -p.ay;
      p.az = -p.az;
    }
    bool side = neighbour(la) || neighbour(lb);
    if (side) {
      if (fabs(p.ax) < .5 * fabs(p.ay) + .5 * fabs(p.az)) continue;
    }
    J[(uint64_t)a << 32 | b | (side ? SIDE | (p.x / p.w > (x0 + x1) / 2 ? 1ull << 61 : 0) : 0)].add(p);
  }
  std::vector<std::pair<uint64_t, Patch>> js(J.begin(), J.end());
  std::sort(js.begin(), js.end(), [](auto& a, auto& b) { return a.first < b.first; });
  int wrapped = 0, tiny = 0;
  for (auto& e : js) {
    Patch p = e.second;
    bool side = e.first & SIDE;
    Joint q;
    q.a = (uint32_t)(e.first >> 32) & 0x1fffffff;
    q.b = (uint32_t)e.first;
    if (side) p.ay = p.az = 0;
    f3 A = v3((float)p.ax, (float)p.ay, (float)p.az) * H * H;
    float full = (float)p.w * H * H, flat = simd_length(A);
    if (p.w < 3 || full < .004f || (side && flat < .3f * full)) {
      tiny++;
      continue;
    }
    q.p = v3((float)(p.x / p.w), (float)(p.y / p.w), (float)(p.z / p.w));
    q.n = flat > 1e-6f ? A / flat : v3(0, 1, 0);
    if (flat < .45f * full) {
      wrapped++;
      q.area = std::max(flat, .45f * full);
    } else q.area = flat;
    double c[6] = {p.xx / p.w - q.p.x * (double)q.p.x, p.yy / p.w - q.p.y * (double)q.p.y,
                   p.zz / p.w - q.p.z * (double)q.p.z, p.xy / p.w - q.p.x * (double)q.p.y,
                   p.xz / p.w - q.p.x * (double)q.p.z, p.yz / p.w - q.p.y * (double)q.p.z};
    simd_float3x3 C = simd_matrix(v3(c[0], c[3], c[4]), v3(c[3], c[1], c[5]), v3(c[4], c[5], c[2]));
    f3 u = norm(simd_cross(fabsf(q.n.y) < .9f ? v3(0, 1, 0) : v3(1, 0, 0), q.n)), v = simd_cross(q.n, u);
    float uu = simd_dot(u, simd_mul(C, u)), vv = simd_dot(v, simd_mul(C, v)), uv = simd_dot(u, simd_mul(C, v)),
          th = .5f * atan2f(2 * uv, uu - vv);
    f3 ru = u * cosf(th) + v * sinf(th);
    q.u = ru;
    q.v = simd_cross(q.n, ru);
    float su = sqrtf(std::max(1e-6f, 3 * simd_dot(q.u, simd_mul(C, q.u)))),
          sv = sqrtf(std::max(1e-6f, 3 * simd_dot(q.v, simd_mul(C, q.v))));
    q.hu = std::max(su, .3f * H);
    q.hv = std::max(sv, .3f * H);
    float k = sqrtf(q.area / (4 * q.hu * q.hv));
    if (k < 1) {
      q.hu *= k;
      q.hv *= k;
    }
    q.area = std::max(q.area, 1e-3f);
    const Body &ba = B.body[q.a], &bb = B.body[q.b];
    bool wood = ba.kind == K_ROOF || ba.kind == K_TIMBER || bb.kind == K_ROOF || bb.kind == K_TIMBER, iron = false;
    for (uint32_t w : {q.a, q.b})
      if (w) iron |= s.group[s.stones[id[member[w][0]]].zone] == 4;
    q.mu = side ? 0 : .7f;
    q.pull = 1e5f * q.area;
    q.shear = 1.5e5f * q.area;
    bool carved = ba.kind == K_ORNAMENT || ba.kind == K_TRACERY || bb.kind == K_ORNAMENT || bb.kind == K_TRACERY;
    if (carved && !side) {
      q.pull = std::max(q.pull, 25e3f);
      q.shear = std::max(q.shear, 25e3f);
    }
    if (wood) {
      bool both = (ba.kind == K_ROOF || ba.kind == K_TIMBER) && (bb.kind == K_ROOF || bb.kind == K_TIMBER);
      q.pull = both ? 45e3f : 2e3f;
      q.shear = both ? 45e3f : 15e3f;
    }
    if (iron) {
      q.pull = 60e3f;
      q.shear = 60e3f;
    }
    if (side) q.pull = q.shear = 0;
    for (uint32_t w : {q.a, q.b})
      if (q.area > faceW[w]) {
        faceW[w] = q.area;
        face[w] = q.n;
      }
    B.joint.push_back(q);
  }
  for (uint32_t b = 1; b < B.body.size(); b++)
    if (s.group[s.stones[id[member[b][0]]].zone] == 4) {
      // a crown hangs from the boss of the vault
      float top = -1e9f;
      f3 at = v3(0, 0, 0);
      for (uint32_t k : member[b]) {
        const Stone& q = s.stones[id[k]];
        if (q.hi.y > top) {
          top = q.hi.y;
          at = v3(q.mid().x, q.hi.y, q.mid().z);
        }
      }
      bool has = false;
      for (auto& q : B.joint) has |= q.a == b || q.b == b;
      if (has) continue;
      float best = 1e9f;
      uint32_t to = 0;
      for (uint32_t k = 0; k < n; k++)
        if (role[k] == 1 && s.group[s.stones[id[k]].zone] == 0) {
          const Stone& q = s.stones[id[k]];
          float l = simd_length(simd_max(simd_max(q.lo - at, at - q.hi), v3(0, 0, 0)));
          if (l < best) {
            best = l;
            to = bodyOf[k];
          }
        }
      if (to) {
        Joint q;
        q.a = std::min(b, to);
        q.b = std::max(b, to);
        q.p = at;
        q.n = v3(0, q.a == b ? 1 : -1, 0);
        q.u = v3(1, 0, 0);
        q.v = simd_cross(q.n, q.u);
        q.hu = q.hv = .03f;
        q.area = .01f;
        q.mu = .7f;
        q.pull = q.shear = 60e3f;
        B.joint.push_back(q);
      }
    }
  // what touches only the neighbouring bay stays with it
  std::vector<uint8_t> held(B.body.size());
  for (auto& q : B.joint)
    if (q.mu > 0) held[q.a] = held[q.b] = 1;
  int alone = 0;
  double total = 0, V = 0;
  std::vector<f3> pts;
  for (uint32_t b = 1; b < B.body.size(); b++) {
    Body& q = B.body[b];
    double m = 0;
    simd_double3 c = simd_make_double3(0, 0, 0);
    simd_double3x3 S = simd_diagonal_matrix(simd_make_double3(0, 0, 0));
    q.stone0 = (uint32_t)B.stone.size();
    q.box0 = (uint32_t)B.box.size();
    for (uint32_t k : member[b]) {
      double d = density(s.stones[id[k]]);
      m += lump[k].v * d;
      c += lump[k].c * lump[k].v * d;
      S = simd_add(S, simd_mul(d, lump[k].S));
      B.stone.push_back(id[k]);
      V += lump[k].v;
    }
    c /= m;
    for (int r = 0; r < 3; r++)
      for (int e = 0; e < 3; e++) S.columns[e][r] -= m * c[r] * c[e];
    double tr = S.columns[0][0] + S.columns[1][1] + S.columns[2][2];
    for (int r = 0; r < 3; r++)
      for (int e = 0; e < 3; e++) q.I.columns[e][r] = (float)((r == e ? tr : 0) - S.columns[e][r]);
    q.mass = (float)m;
    q.c = simd_float(c);
    q.stoneN = (uint32_t)B.stone.size() - q.stone0;
    q.fixed = !held[b];
    alone += q.fixed;
    total += m;
    // Boxes for collisions: the pieces that make up nearly all of the body
    std::vector<uint32_t> big_ = member[b];
    std::sort(big_.begin(), big_.end(), [&](uint32_t a, uint32_t e) { return lump[a].v > lump[e].v; });
    double got = 0, want = 0;
    for (uint32_t k : big_) want += lump[k].v;
    size_t most = q.kind == K_ROOF || q.kind == K_TIMBER ? 10 : 4;
    for (size_t k = 0; k < big_.size() && k < most && got < .93 * want; k++) {
      const Stone& t = s.stones[id[big_[k]]];
      got += lump[big_[k]].v;
      pts.clear();
      for (uint32_t i = t.v0; i < t.v0 + t.vn; i++) pts.push_back(v3(s.pos[i].x, s.pos[i].y, s.pos[i].z));
      Box x;
      axes(pts, face[b], x);
      x.body = b;
      x.h = simd_max(x.h - .004f, v3(.01f, .01f, .01f));
      B.box.push_back(x);
    }
    q.boxN = (uint32_t)B.box.size() - q.box0;
  }
  // iron cramps in lead, sized for the piece that they hold; springers tail into the wall
  {
    std::vector<int> beds_(B.body.size());
    for (auto& q : B.joint) beds_[q.a]++, beds_[q.b]++;
    for (auto& q : B.joint) {
      if (!q.a || q.mu == 0) continue;
      const Body &a = B.body[q.a], &b = B.body[q.b];
      const Body& l = a.mass < b.mass ? a : b;
      bool carved = a.kind == K_ORNAMENT || a.kind == K_TRACERY || b.kind == K_ORNAMENT || b.kind == K_TRACERY,
           spring = (a.kind == K_PIER || b.kind == K_PIER) && q.p.y > ySpr - .1f;
      float need = 0;
      if (carved) need = 250 * l.mass;
      if (std::min(beds_[q.a], beds_[q.b]) == 1) need = std::max(need, 600 * l.mass);
      if (spring) need = std::max(need, 2.5e5f);
      q.pull = std::max(q.pull, std::min(need, 4e5f));
      q.shear = std::max(q.shear, std::min(need, 4e5f));
    }
  }
  say("%zu stones: %zu blocks, %zu beds, %zu boxes, %.0f t, %.0f m3", n, B.body.size() - 1, B.joint.size(),
      B.box.size(), total / 1000, V);
  say("cut in %.1f s", CFAbsoluteTimeGetCurrent() - clock);
  say("carving without contact %d, stones inside others %d, blocks without contact %d, beds that wrap round %d, too "
      "small %d, grid %d x %d x %d",
      loose, buried, alone, wrapped, tiny, X, Y, Z);
  return B;
}
