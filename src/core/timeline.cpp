#include "timeline.h"
#include "plan.h"
#include <dispatch/dispatch.h>

Order::Order(const Scene& s) {
  // what stood there before the work is a zone of its own
  const size_t nz = works = s.group.size();
  std::vector<std::vector<uint32_t>> z(nz + 2), old(nz);
  for (uint32_t i = 0; i < s.stones.size(); i++) {
    const Stone& q = s.stones[i];
    if (q.mat == M_GLASS) z[nz].push_back(i);
    else if (q.mat == M_FLAME) z[nz + 1].push_back(i);
    else (q.t <= 0 ? old : z)[q.zone].push_back(i);
  }
  std::vector<uint8_t> group = s.group;
  group.resize(nz + 2);
  for (size_t k = 0; k < nz; k++)
    if (old[k].size()) {
      z.push_back(std::move(old[k]));
      group.push_back(s.group[k]);
    }
  const size_t all = z.size(), glass = nz, flame = nz + 1;
  auto* zp = z.data();
  const Stone* st = s.stones.data();
  dispatch_apply(all, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t k) {
    if (k != glass)
      std::stable_sort(zp[k].begin(), zp[k].end(), [&](uint32_t a, uint32_t b) { return st[a].t < st[b].t; });
  });
  ord.reserve(s.stones.size());
  tri.reserve(s.stones.size() + 1);
  t.reserve(s.stones.size());
  uint32_t n = 0;
  for (size_t k = 0; k < all; k++) {
    Zone q;
    q.s0 = (uint32_t)ord.size();
    q.n = (uint32_t)z[k].size();
    q.group = group[k];
    q.old = k > flame;
    uint32_t first = n;
    for (uint32_t i : z[k]) {
      ord.push_back(i);
      tri.push_back(n);
      t.push_back(st[i].t);
      n += st[i].in / 3;
    }
    uint32_t total = n - first, C = 1;
    while (total / C > 26000 && C < 64) C *= 2;
    if (k == flame) C = 64;
    if (q.old) C = 1;
    q.cut.push_back(0);
    uint32_t j = 0;
    for (uint32_t c = 1; c <= C; c++) {
      if (k == flame) j = q.n * c / C;
      else
        while (j < q.n && (uint64_t)((j + 1 < q.n ? tri[q.s0 + j + 1] : n) - first) * C <= (uint64_t)total * c) j++;
      q.cut.push_back(c == C ? q.n : j);
    }
    zones.push_back(q);
  }
  tri.push_back(n);
  auto height = [&](uint32_t k) { return above({0}, st[ord[k]].mid()); };
  for (size_t z = 0; z < all; z++) {
    Zone& q = zones[z];
    const bool stays = z == glass || q.old || q.group == 1 || q.group > 4;
    for (uint32_t c = 0, e; !stays && c + 1 < q.cut.size(); c = e) {
      // small runs leave together: a thousand small ray structures cost more time than their triangles
      std::vector<uint32_t> v[2];
      float top = -1e9f;
      for (e = c; e + 1 < q.cut.size() && (e == c || (z != flame && v[0].size() < 1000)); e++)
        for (uint32_t k = q.s0 + q.cut[e]; k < q.s0 + q.cut[e + 1]; k++) {
          v[st[ord[k]].in != BLOCK * 3].push_back(k);
          top = std::max(top, height(k));
        }
      q.top.insert(q.top.end(), e - c, top);
      if (z == flame) continue;
      for (int carved = 0; carved < 2; carved++) {
        auto& w = v[carved];
        std::sort(w.begin(), w.end(), [&](uint32_t a, uint32_t b) {
          const float x = height(a), y = height(b);
          return x != y ? x < y : a < b;
        });
        for (size_t a = 0, b; a < w.size(); a = b) {
          for (b = a + 1; b < w.size() && (!carved || height(w[b]) < height(w[a]) + 1);) b++;
          q.slice.push_back({c, (uint32_t)(leave.size() + a), (uint32_t)(leave.size() + b), height(w[a]),
                             height(w[b - 1]), carved > 0});
        }
        leave.insert(leave.end(), w.begin(), w.end());
      }
    }
  }
}

// copy: puts the part of the stone at one place from the old row into the new one
template <class T, class F>
static void turn(Row<T>& row, size_t places, const F& copy) {
  Row<T> next(row.size());
  T* to = next.data();
  const T* from = row.data();
  const F* f = &copy;
  dispatch_apply(64, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t j) {
    for (size_t i = places * j / 64; i < places * (j + 1) / 64; i++) (*f)(to, from, i);
  });
  row.swap(next);
}
void arrange(Scene& s, const Order& o) {
  const size_t n = o.ord.size();
  auto stone = [&](size_t i) -> Stone& { return s.stones[o.ord[i]]; };
  std::vector<uint32_t> at(n + 1);  // first corner at each place
  for (size_t i = 0; i < n; i++) at[i + 1] = at[i] + stone(i).vn;
  turn(s.pos, n, [&](PF3* to, const PF3* from, size_t i) {
    const Stone& q = stone(i);
    memcpy(to + at[i], from + q.v0, q.vn * sizeof(PF3));
  });
  turn(s.prim, n, [&](Prim* to, const Prim* from, size_t i) {
    const Stone& q = stone(i);
    memcpy(to + o.tri[i], from + q.i0 / 3, q.in / 3 * sizeof(Prim));
  });
  turn(s.idx, n, [&](uint32_t* to, const uint32_t* from, size_t i) {
    const Stone& q = stone(i);
    for (uint32_t k = 0; k < q.in; k++) to[o.tri[i] * 3 + k] = from[q.i0 + k] - q.v0 + at[i];
  });
  for (size_t i = 0; i < n; i++) {
    stone(i).i0 = o.tri[i] * 3;
    stone(i).v0 = at[i];
  }
}

static inline float easeIn(float x) {
  x = clampf(x, 0, 1);
  return x * x;
}
simd_float4x4 inFlight(const Stone& q, float u) {
  if (u >= 1) return matrix_identity_float4x4;
  // ground only rises
  if (q.kind == K_LAND) {
    simd_float4x4 m = matrix_identity_float4x4;
    m.columns[3].y = -.7f * (1 - smooth(0, 1, u)) - (u <= 0 ? 3 : 0);
    return m;
  }
  uint32_t h = hash32(q.seed * 2654435761u + 5);
  auto R = [&] {
    h = hash32(h + 0x9e3779b9u);
    return (h >> 8) / 16777216.0f;
  };
  f3 c = q.mid(), size = q.hi - q.lo;
  float big = simd_length(size), e = 1 - u;
  f3 out = c - v3(clampf(c.x, -62, 30), 0, 0);
  out.y = 0;
  out = simd_length(out) > .4f ? norm(out) : v3(R() - .5f, 0, R() - .5f);
  if (q.kind == K_TOWN) out = norm(v3(R() - .5f, 0, R() - .5f));
  f3 side = v3(out.z, 0, -out.x);
  bool inside = q.kind == K_WEB || q.kind == K_RIB || q.kind == K_FURNITURE || q.kind == K_FLOOR;
  bool light = q.kind == K_SCAFFOLD;
  float away = (inside ? .8f : 3.2f) + 2.5f * R(), lift = (light ? 1.2f : 2.6f) + 4.2f * R(),
        swing = (R() - .5f) * 3.5f;
  if (light) away *= .5f;
  // first across, then straight down, soft at the end
  float kh = easeIn(1 - u / .82f), kv = e * e, kr = easeIn(1 - u / .88f);
  f3 d = (out * away + side * swing) * kh + v3(0, lift * kv, 0);
  f3 ax = norm(v3(R() - .5f, R() - .5f, R() - .5f));
  float a = kr * (big > 3 ? .35f : 1.5f) * (.5f + R()), s = smooth(0, .30f, u);
  s = std::max(s, .001f);
  simd_quatf r = simd_quaternion(a, ax);
  simd_float4x4 m = simd_matrix4x4(r);
  for (int k = 0; k < 3; k++) m.columns[k] *= s;
  f3 o = c + d - simd_act(r, c) * s;
  m.columns[3] = simd_make_float4(o, 1);
  return m;
}

void standAt(const Scene& s, const Order& o, float T, float F, float T0, float F0, Stand& out) {
  // the runs that are complete come first: they hold the same stones until they have landed
  out.finished = false;
  out.time = T;
  out.parts.assign(o.zones.size(), 0);
  out.movers.clear();
  out.steady.clear();
  std::vector<Mover> late;
  for (size_t z = 0; z < o.zones.size(); z++) {
    if (z == o.glass() || z == o.flames()) continue;
    const Order::Zone& q = o.zones[z];
    auto b = o.t.begin() + q.s0, e = b + q.n;
    if (q.group == 5) {
      for (uint32_t k = q.s0; k < q.s0 + q.n; k++) {
        const Stone& st = s.stones[o.ord[k]];
        if (st.t - F < T && T < st.t2 + F) late.push_back({k, {}, {}});
      }
      continue;
    }
    uint32_t landed = (uint32_t)(std::upper_bound(b, e, T) - b),
             started = (uint32_t)(std::lower_bound(b, e, T + F) - b);
    uint32_t c = (uint32_t)(std::upper_bound(q.cut.begin(), q.cut.end(), landed) - q.cut.begin()) - 1;
    out.parts[z] = (uint16_t)c;
    uint32_t k = q.cut[c];
    for (size_t i = c + 1; i < q.cut.size() && q.cut[i] <= started; i++)
      if (q.cut[i] > k) {
        while (k < q.cut[i]) out.movers.push_back({q.s0 + k++, {}, {}});
        out.steady.push_back((uint32_t)out.movers.size());
      }
    while (k < started) late.push_back({q.s0 + k++, {}, {}});
  }
  out.movers.insert(out.movers.end(), late.begin(), late.end());
  out.parts[o.glass()] = (uint16_t)(o.zones[o.glass()].cut.size() - 1);
  {
    const Order::Zone& q = o.zones[o.flames()];
    auto b = o.t.begin() + q.s0;
    uint32_t lit = (uint32_t)(std::upper_bound(b, b + q.n, T) - b);
    out.parts[o.flames()] = (uint16_t)(std::upper_bound(q.cut.begin(), q.cut.end(), lit) - q.cut.begin() - 1);
  }
  Mover* M = out.movers.data();
  size_t n = out.movers.size();
  const Order* op = &o;
  const Scene* sp = &s;
  auto progress = [](const Stone& q, float T, float F) {
    F = std::max(F, 1e-6f);
    float u = clampf(1 - (q.t - T) / F, 0, 1);
    if (q.t2 < 8 && T > q.t2) u = clampf(1 - (T - q.t2) / F, 0, 1);
    return u;
  };
  dispatch_apply(16, dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0), ^(size_t j) {
    for (size_t i = n * j / 16; i < n * (j + 1) / 16; i++) {
      const Stone& q = sp->stones[op->ord[M[i].place]];
      M[i].now = inFlight(q, progress(q, T, F));
      M[i].before = inFlight(q, progress(q, T0, F0));
    }
  });
}

// so far above the front a stone has vanished
static float goneAt(bool live, bool carved) { return !live ? 75 : carved ? 2 : 50; }
static simd_float4x4 hung(const Stone& q, const Open& a, float gone) {
  const f3 c = q.mid();
  const float d = above(a, c);
  if (d <= 0) return matrix_identity_float4x4;
  uint32_t h = hash32(q.seed * 2654435761u + 5);
  auto R = [&] {
    h = hash32(h + 0x9e3779b9u);
    return (h >> 8) / 16777216.0f;
  };
  // a few stones are far ahead of the others
  const float e = d / (d + 14), g = d * e, far = 1 + 5 * powf(R(), 9);
  const bool big = simd_length(q.hi - q.lo) > 3;
  const f3 out = v3(c.x - clampf(c.x, -62, 30), 0, c.z), stray = v3(R() - .5f, .8f * (R() - .3f), R() - .5f),
           to = v3(0, 2.2f * g, 0) + out * (.10f * g) + stray * (48 * e * e * far);
  const f3 ax = norm(v3(R() - .5f, R() - .5f, R() - .5f));
  const float w = (2 * e * e * (.3f + R()) + .30f * e * a.clock * (R() - .5f)) * (big ? .5f : 1.4f),
              s = std::max(.001f, 1 - smooth(gone * .6f, gone, d));
  simd_float4x4 m = simd_matrix4x4(simd_quaternion(w, ax));
  for (int k = 0; k < 3; k++) m.columns[k] *= s;
  const simd_float4 o = simd_mul(m, simd_make_float4(c, 0));
  m.columns[3] = simd_make_float4(c + to - o.xyz, 1);
  return m;
}
void openAt(const Scene& s, const Order& o, const Open& a, const Open& b, bool live, Stand& out) {
  standAt(s, o, 2, 0, 2, 0, out);
  out.open = a;
  out.coarse = live;
  const float low = std::min(a.front, b.front), high = std::max(a.front, b.front);
  for (size_t z = 0; z < o.zones.size(); z++) {
    const Order::Zone& q = o.zones[z];
    if (q.top.empty()) continue;
    uint32_t c = 0;
    while (c < q.top.size() && q.top[c] <= low) c++;
    out.parts[z] = (uint16_t)c;
    for (const Order::Slice& v : q.slice)
      if (v.run >= c && v.low < high + goneAt(live, v.carved)) {
        for (uint32_t k = v.from; k < v.to; k++) out.movers.push_back({o.leave[k], {}, {}});
        out.steady.push_back((uint32_t)out.movers.size());
      }
  }
  Mover* M = out.movers.data();
  const size_t n = out.movers.size();
  const Order* op = &o;
  const Scene* sp = &s;
  dispatch_apply(16, dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0), ^(size_t j) {
    for (size_t i = n * j / 16; i < n * (j + 1) / 16; i++) {
      const Stone& q = sp->stones[op->ord[M[i].place]];
      const float gone = goneAt(live, q.in != BLOCK * 3);
      M[i].now = hung(q, a, gone);
      M[i].before = hung(q, b, gone);
    }
  });
}
