#include "fall.h"
#include "../core/plan.h"
#include <dispatch/dispatch.h>

// the middle of the bay, where the crown hangs
static float x0Of(float x) { return plan::XN0 - (floorf((plan::XN0 - x) / plan::BL) + .5f) * plan::BL; }
bool Fall::open(const Scene& s, const Order& o, const char* path) {
  if (!rec.load(path)) return false;
  bay = cutBay(s, rec.x0, rec.x1, rec.cell);
  if (bay.body.size() != rec.bodies || bay.joint.size() != rec.beds) return false;
  scene = &s;
  links.reset(new Links(bay));
  std::vector<uint32_t> at(s.stones.size());
  for (uint32_t k = 0; k < o.ord.size(); k++) at[o.ord[k]] = k;
  in.assign(o.ord.size(), 0);
  taken.assign(bay.body.size(), 0);
  for (uint32_t b : rec.taken) taken[b] = 1;
  for (uint32_t b = 1; b < bay.body.size(); b++)
    for (uint32_t k = 0; k < bay.body[b].stoneN; k++) {
      uint32_t p = at[bay.stone[bay.body[b].stone0 + k]];
      in[p] = 1;
      place.push_back(p);
      body.push_back(b);
    }
  for (uint32_t i : bay.gone) in[at[i]] = 2;
  // nobody is in the church
  for (uint32_t i = 0; i < s.stones.size(); i++)
    if (s.stones[i].mat == M_CLOTH && s.group[s.stones[i].zone] == 4) in[at[i]] = 2;
  for (uint32_t i : bay.crown) {
    const Stone& q = s.stones[i];
    in[at[i]] = 1;
    float x = x0Of(q.mid().x);
    auto c = std::find_if(crown.begin(), crown.end(), [&](const Crown& k) { return k.x == x; });
    if (c == crown.end()) {
      crown.push_back({x, 1e9f, 0, {}, {}});
      c = crown.end() - 1;
    }
    (q.hi.y > 20 ? c->chain : c->ring).push_back(at[i]);
  }
  for (Crown& c : crown) {  // it hangs on the stone at the top of its chain
    float best = 1e9f;
    for (uint32_t b = 1; b < bay.body.size(); b++) {
      float d = simd_distance(bay.body[b].c, v3(c.x, plan::yBoss, 0));
      if (d < best) {
        best = d;
        c.boss = b;
      }
    }
    for (size_t f = 0; f < rec.frame.size() && c.falls > 1e8f; f++)
      for (size_t i = 0; i < rec.frame[f].id.size(); i++)
        if (rec.frame[f].id[i] == c.boss) {
          const float* p = rec.frame[f].pose[i].p;
          if (simd_length(v3(p[0], p[1], p[2]) - bay.body[c.boss].c) > .12f) c.falls = f / 60.f;
        }
  }
  // A window breaks when the stone round it has moved a hand's width
  for (uint32_t w = 0; w < s.windows.size(); w++) {
    const Window& q = s.windows[w];
    f3 c = q.o + (q.u + q.v) * .5f;
    if (c.x < rec.x0 || c.x > rec.x1 || fabsf(c.z) > 17) continue;
    in[at[q.firstStone]] = 3;
    std::vector<uint8_t> near(bay.body.size());
    f3 lo = simd_min(simd_min(q.o, q.o + q.u), simd_min(q.o + q.v, q.o + q.u + q.v)) - .3f,
       hi = simd_max(simd_max(q.o, q.o + q.u), simd_max(q.o + q.v, q.o + q.u + q.v)) + .3f;
    for (uint32_t b = 1; b < bay.body.size(); b++)
      near[b] = simd_all(bay.body[b].c > lo) && simd_all(bay.body[b].c < hi);
    float when = 1e9f;
    for (size_t f = 0; f < rec.frame.size() && when > 1e8f; f++)
      for (size_t i = 0; i < rec.frame[f].id.size(); i++) {
        uint32_t b = rec.frame[f].id[i];
        if (!near[b]) continue;
        const float* p = rec.frame[f].pose[i].p;
        if (simd_length(v3(p[0], p[1], p[2]) - bay.body[b].c) > .09f) {
          when = f / 60.f;
          break;
        }
      }
    pane.push_back({w, when});
  }
  // neighbours lie side by side in the list, so that the renderer can keep them in structures of their own
  for (uint32_t i = 0; i < place.size(); i++)
    if (!taken[body[i]]) part.push_back(i);
  std::sort(part.begin(), part.end(), [&](uint32_t a, uint32_t b) {
    f3 p = bay.body[body[a]].c, q = bay.body[body[b]].c;
    int u = (int)floorf((p.x - rec.x0) / 5.6f) * 2 + (p.z > 0), v = (int)floorf((q.x - rec.x0) / 5.6f) * 2 + (q.z > 0);
    return u != v ? u < v : a < b;
  });
  PART = part.size() / 8 + 1;
  chips(s, o);
  return true;
}
void Fall::ready(Renderer& R) {
  std::vector<uint32_t> w;
  for (auto& p : pane) w.push_back(p.window);
  R.setPart(in, w, rec.x0, rec.x1);
}

void Fall::chips(const Scene& s, const Order& o) {
  uint32_t first = 0, n = 0;
  for (auto& z : o.zones)
    if (z.group == 6) {
      first = z.s0;
      n = z.n;
    }
  if (!n) return;
  uint32_t h = 7;
  auto R = [&](float a, float b) {
    h = hash32(h + 0x9e3779b9u);
    return a + (b - a) * (h >> 8) / 16777216.f;
  };
  auto add = [&](float t, f3 p, f3 v, float size) {
    Chip c;
    c.t = t;
    c.p = p;
    c.v = v;
    c.size = size;
    c.axis = norm(v3(R(-1, 1), R(-1, 1), R(-1, 1)));
    c.spin = R(-9, 9);
    c.place = first + (uint32_t)R(0, n - .01f);
    float g = 9.81f, y = p.y - size * .3f, d = v.y * v.y + 2 * g * std::max(0.f, y);
    c.land = (v.y + sqrtf(d)) / g;
    c.hop = R(.10f, .30f) * sqrtf(d);
    chip.push_back(c);
  };
  for (const Knock& k : rec.knock) {
    int m = (int)std::min(14.f, 1 + sqrtf(k.energy) / 45);
    for (int i = 0; i < m; i++) {
      if (R(0, 1) > .34f) continue;
      f3 d = norm(v3(R(-1, 1), R(.1f, 1.3f), R(-1, 1)));
      add(k.t, k.p + d * .1f, d * R(1, 2 + std::min(6.f, sqrtf(k.energy) / 60)),
          R(.02f, .09f) * (R(0, 1) < .12f ? 2.2f : 1));
    }
  }
  for (const Crack& c : rec.crack) {
    const Joint& q = bay.joint[c.bed];
    if (R(0, 1) > .12f) continue;
    uint8_t k = bay.body[q.b].kind;
    if (k != K_WEB && k != K_RIB && k != K_ARCH && k != K_WALL) continue;
    f3 at = q.p + q.u * R(-q.hu, q.hu) + q.v * R(-q.hv, q.hv);
    float down = k == K_WEB || k == K_RIB ? -.18f : 0;
    at.y += down;
    add(c.t + R(0, .25f), at, v3(R(-.15f, .15f), R(-.3f, 0), R(-.15f, .15f)), R(.008f, .035f));
  }
  std::sort(chip.begin(), chip.end(), [](const Chip& a, const Chip& b) { return a.t < b.t; });
}
simd_float4x4 Fall::chipAt(const Chip& c, float t) const {
  float a = t - c.t, g = 9.81f;
  f3 p;
  float turn;
  if (a < c.land) {
    p = c.p + c.v * a;
    p.y -= .5f * g * a * a;
    turn = c.spin * a;
  } else {
    float b = a - c.land, T = 2 * c.hop / g, e = std::min(b, T);
    p = c.p + c.v * (c.land + .45f * e);
    p.y = c.size * .3f + c.hop * e - .5f * g * e * e;
    turn = c.spin * (c.land + .5f * e);
  }
  simd_float4x4 m = simd_matrix4x4(simd_quaternion(turn, c.axis));
  for (int k = 0; k < 3; k++) m.columns[k] *= c.size;
  m.columns[3] = simd_make_float4(p, 1);
  return m;
}

simd_float4x4 Fall::crownAt(const Crown& c, float t, bool chain) const {
  // the ring falls eight metres, lands on one side and rattles to rest; the chain runs down after it
  float a = t - c.falls;
  if (a <= 0) return matrix_identity_float4x4;
  const float g = 9.81f, H = 7.95f, r = 1.75f, L = .16f, land = sqrtf(2 * (H - r * sinf(L)) / g);
  simd_float4x4 m = matrix_identity_float4x4;
  if (chain) {
    m.columns[3].y = -std::min(40.f, .5f * g * a * a);
    return m;
  }
  float b = a - land, lean = b < 0 ? L * a / land : L * expf(-7 * b) * cosf(22 * b),
        down = b < 0 ? .5f * g * a * a : H - r * fabsf(sinf(lean));
  m = simd_matrix4x4(simd_quaternion(c.boss % 2 ? lean : -lean, norm(v3(.8f, 0, .6f))));
  f3 o = v3(c.x, 8.2f, 0);
  m.columns[3] = simd_make_float4(o - simd_mul(m, simd_make_float4(o, 0)).xyz - v3(0, down, 0), 1);
  return m;
}
void Fall::show(Renderer& R, float t, float before, bool lines) {
  rec.at(std::max(0.f, t), bay, now, moved);
  rec.at(std::max(0.f, before), bay, then, moved);
  R.stand = Stand();
  R.partFree = true;
  const size_t CHIPS = 5000;
  auto& M = R.stand.movers;
  M.reserve(place.size() + chip.size() + 400);
  R.stand.jump = fabsf(t - shown) > .15f;
  shown = t;
  auto leaving = [&](const Stone& q, float x) {
    float late = (q.mid().z - 8) * .05f;
    return inFlight(q, clampf((-x - late) / (LEAVE - .4f), 0, 1));
  };
  for (size_t k = 0; k < part.size(); k++) {
    uint32_t i = part[k];
    M.push_back({place[i], now[body[i]], then[body[i]]});
    if ((k + 1) % PART == 0) R.stand.steady.push_back((uint32_t)M.size());
  }
  size_t flies = 0;
  while (flies < chip.size() && chip[flies].t < t) flies++;
  for (size_t k = 0; k < flies; k++) {
    const Chip& c = chip[k];
    M.push_back({c.place, chipAt(c, t), chipAt(c, std::max(before, c.t))});
    if ((k + 1) % CHIPS == 0) R.stand.steady.push_back((uint32_t)M.size());
  }
  for (const Crown& c : crown) {
    auto a = crownAt(c, t, false), b = crownAt(c, before, false);
    for (uint32_t p : c.ring) M.push_back({p, a, b});
    a = crownAt(c, t, true);
    b = crownAt(c, before, true);
    for (uint32_t p : c.chain) M.push_back({p, a, b});
  }
  if (t < 0)
    for (size_t i = 0; i < place.size(); i++)
      if (taken[body[i]]) {
        const Stone& q = scene->stones[bay.stone[i]];
        M.push_back({place[i], leaving(q, t), leaving(q, before)});
      }
  for (size_t k = 0; k < pane.size(); k++) R.setPane((int)k, t < pane[k].breaks);
  if (lines) {
    auto f = t < 0 ? rec.still : rec.flowAt(t);
    R.setLive(strutsOf(bay, *links, f, 1, &now));
  } else R.setLive({});
}

// Share of stone in each cell of the air, from the boxes of the stones
static void fill(std::vector<float>& c, f3 lo, f3 hi, float share) {
  const f3 O = DUST_O;
  f3 a = (lo - O) / DUST_CELL, b = (hi - O) / DUST_CELL;
  int x0 = std::max(0, (int)floorf(a.x)), x1 = std::min(DUST_X - 1, (int)floorf(b.x)),
      y0 = std::max(0, (int)floorf(a.y)), y1 = std::min(DUST_Y - 1, (int)floorf(b.y)),
      z0 = std::max(0, (int)floorf(a.z)), z1 = std::min(DUST_Z - 1, (int)floorf(b.z));
  for (int z = z0; z <= z1; z++)
    for (int y = y0; y <= y1; y++)
      for (int x = x0; x <= x1; x++)
        c[Dust::index(x, y, z)] += share * std::max(0.f, std::min(b.x, x + 1.f) - std::max(a.x, (float)x)) *
                                   std::max(0.f, std::min(b.y, y + 1.f) - std::max(a.y, (float)y)) *
                                   std::max(0.f, std::min(b.z, z + 1.f) - std::max(a.z, (float)z));
}
void Fall::solids(Renderer& R, float t) {
  // thin shells must hold the air too
  if (fabsf(t - wallsAt) < .1f) return;
  wallsAt = t;
  const Scene& s = *scene;
  auto cells = [&](const Stone& q) {
    return q.kind == K_WEB || q.kind == K_ROOF                              ? 2.2f
           : q.kind == K_RIB || q.kind == K_TRACERY || q.kind == K_ORNAMENT ? .7f
                                                                            : 1.05f;
  };
  if (base.empty()) {
    base.assign((size_t)DUST_X * DUST_Y * DUST_Z, 0);
    std::vector<uint8_t> mine(s.stones.size());
    for (uint32_t i : bay.stone) mine[i] = 1;
    for (uint32_t i : bay.gone) mine[i] = 1;
    for (uint32_t i = 0; i < s.stones.size(); i++) {
      const Stone& q = s.stones[i];
      int g = s.group[q.zone];
      if (mine[i] || g == 5 || g == 6 || q.mat == M_GLASS || q.mat == M_FLAME || q.kind == K_FURNITURE) continue;
      fill(base, q.lo, q.hi, cells(q));
    }
  }
  std::vector<float> c = base;
  rec.at(std::max(0.f, t), bay, now, moved);
  rec.at(std::max(0.f, t - 1 / 30.f), bay, then, moved);
  for (size_t i = 0; i < bay.stone.size(); i++) {
    uint32_t b = body[i];
    if (taken[b]) continue;
    const Stone& q = s.stones[bay.stone[i]];
    f3 at = simd_mul(now[b], simd_make_float4(q.mid(), 1)).xyz,
       was = simd_mul(then[b], simd_make_float4(q.mid(), 1)).xyz;
    if (simd_distance(at, was) > .02f) continue;
    f3 d = at - q.mid();
    fill(c, q.lo + d, q.hi + d, cells(q));
  }
  R.dust->walls(c);
}
static void makeDust(Renderer& R) {
  if (R.dust) return;
  Renderer* r = &R;
  R.dust.reset(new Dust(R.dev, [r](NSString* n) { return r->pso(n); }));
}
void Fall::stir(Renderer& R, id<MTLCommandBuffer> cb, float from, float to, bool half) {
  makeDust(R);
  if (to <= from || to <= 0) return;
  solids(R, to);
  float dt = to - from;
  std::vector<Puff> puff;
  std::vector<simd_float4x4> a, b;
  std::vector<uint8_t> m;
  rec.at(std::max(0.f, from), bay, a, m);
  rec.at(std::max(0.f, to), bay, b, m);
  for (uint32_t i = 1; i < bay.body.size(); i++)
    if (m[i] && !taken[i]) {
      const Body& q = bay.body[i];
      f3 p = simd_mul(b[i], simd_make_float4(q.c, 1)).xyz, v = (p - simd_mul(a[i], simd_make_float4(q.c, 1)).xyz) / dt;
      float s = simd_length(v);
      if (s < .8f) continue;
      float r = cbrtf(q.mass / 2300) * .62f + .15f;
      puff.push_back({p, v * .8f, r, std::min(1.f, .30f + r * .6f), std::min(.05f, .0012f * s * s) * dt * 6, 0});
    }
  for (const Knock& k : rec.knock)
    if (k.t >= from && k.t < to) {
      float e = sqrtf(k.energy);
      uint32_t h = hash32((uint32_t)(k.t * 977) + (uint32_t)(k.p.x * 131 + k.p.z * 57));
      auto rnd = [&] {
        h = hash32(h + 0x9e3779b9u);
        return (h >> 8) / 8388608.f - 1;
      };
      float r = std::min(1.9f, .7f + e / 220);
      for (int i = 0; i < 5; i++) {
        f3 d = v3(rnd(), .5f + .5f * rnd(), rnd());
        puff.push_back({k.p + d * r * .8f, d * std::min(3.f, e / 70), r * (.65f + .3f * rnd()), .12f,
                        std::min(.7f, .0021f * e), std::min(3.f, .008f * e)});
      }
    }
  for (const Crack& k : rec.crack)
    if (k.t >= from && k.t < to) {
      const Joint& q = bay.joint[k.bed];
      if (bay.body[q.b].kind == K_WEB || bay.body[q.b].kind == K_RIB)
        puff.push_back({q.p - v3(0, .25f, 0), v3(0, -.7f, 0), .42f, .10f, .05f, 0});
    }
  if (half) {
    R.dust->half(cb, puff, dt);
    airAt = (from + to) / 2;
    halfTo = to;
  } else {
    R.dust->step(cb, puff, dt);
    airAt = to;
  }
}
void Fall::settle(Renderer& R, float to) {
  if (airAt > to || airAt < 0 || !R.dust) {
    if (R.dust) R.dust->clear();
    airAt = 0;
    wallsAt = -1e9f;
  }
  while (airAt < to - 1e-4f) {
    @autoreleasepool {
      float n = std::min(to, airAt + 1 / 30.f);
      id<MTLCommandBuffer> cb = [R.queue commandBuffer];
      stir(R, cb, airAt, n);
      [cb commit];
      [cb waitUntilCompleted];
      if (cb.error) {
        NSLog(@"Dust: %@", cb.error);
        return;
      }
      airAt = n;
    }
  }
}

void Fall::follow(Renderer& R, id<MTLCommandBuffer> cb, float to) {
  makeDust(R);
  if (kept.empty()) kept.resize((size_t)length() + 2);
  auto alone = [&](auto f) {
    id<MTLCommandBuffer> c = [R.queue commandBuffer];
    f(c);
    [c commit];
    [c waitUntilCompleted];
  };
  if (airAt < 0 || to < airAt - .04f || to > airAt + 1.5f) {
    // a jump (the end of a step may lie a little ahead): back to the nearest second that is kept; without one the air
    // starts at rest a little earlier
    int k = std::min((int)to, (int)kept.size() - 1);
    while (k > 0 && !kept[k]) k--;
    bool ahead = airAt >= 0 && airAt <= to && airAt >= k;
    // too far to calculate now: this air does not know what fell earlier, so it is not kept
    if (!ahead) {
      if (k > 0) {
        alone([&](id<MTLCommandBuffer> c) { R.dust->back(c, kept[k]); });
        airAt = k;
      } else {
        R.dust->clear();
        airAt = 0;
      }
      whole = true;
      wallsAt = -1e9f;
    }
    if (to > airAt + 3) {
      R.dust->clear();
      airAt = to - 3;
      whole = false;
      wallsAt = -1e9f;
    }
  }
  for (int i = to - airAt > .09f ? 6 : 2; i > 0 && airAt < to - 1e-4f; i--) {
    // half a step for each picture, more when the pictures come slowly
    auto part = [&](id<MTLCommandBuffer> c) {
      if (!R.dust->waits()) {
        stir(R, c, airAt, std::min({airAt + 2 * (to - airAt), airAt + .036f, floorf(airAt + 1e-3f) + 1}), true);
        return;
      }
      R.dust->rest(c);
      airAt = halfTo;
      const int k = (int)(airAt + 1e-3f);
      if (whole && k > 0 && airAt - k < 1e-3f && k < (int)kept.size() && !kept[k]) kept[k] = R.dust->keep(c);
    };
    if (i > 2) alone(part);
    else part(cb);
  }
}
