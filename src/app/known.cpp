// Known problems with known answers, for the statics and for the moving blocks.
#include "../physics/collapse.h"
#include <cstdio>
#include <cstring>
static void block(Bay& B, f3 c, f3 x, f3 y, f3 h, float rho = 2300) {
  Body b;
  b.c = c;
  b.mass = rho * 8 * h.x * h.y * h.z;
  f3 z = simd_cross(x, y);
  simd_float3x3 R = simd_matrix(x, y, z);
  f3 d = v3(h.y * h.y + h.z * h.z, h.x * h.x + h.z * h.z, h.x * h.x + h.y * h.y) * (b.mass / 3);
  b.I = simd_mul(R, simd_mul(simd_diagonal_matrix(d), simd_transpose(R)));
  b.box0 = (uint32_t)B.box.size();
  b.boxN = 1;
  B.box.push_back({c, x, y, z, h, (uint32_t)B.body.size()});
  B.body.push_back(b);
}
static void bed(Bay& B, uint32_t a, uint32_t b, f3 p, f3 n, f3 u, float hu, float hv, float mu = .7f) {
  Joint j;
  j.a = a;
  j.b = b;
  j.p = p;
  j.n = n;
  j.u = u;
  j.v = simd_cross(n, u);
  j.hu = hu;
  j.hv = hv;
  j.area = 4 * hu * hv;
  j.pull = j.shear = 0;
  j.mu = mu;
  B.joint.push_back(j);
}
static Bay empty() {
  Bay B;
  B.x0 = -10;
  B.x1 = 10;
  Body g;
  g.c = v3(0, 0, 0);
  g.fixed = true;
  g.I = simd_diagonal_matrix(v3(1, 1, 1));
  B.body.push_back(g);
  return B;
}
static Bay arch(float thick, int n) {  // half circle, middle radius 5 m, one metre deep
  Bay B = empty();
  const float R = 5, t = thick * R;
  auto at = [&](float a) { return v3(-R * cosf(a), R * sinf(a) + .001f, 0); };
  auto rad = [&](float a) { return v3(-cosf(a), sinf(a), 0); };
  for (int i = 0; i < n; i++) {
    float a = PI * (i + .5f) / n;
    f3 y = rad(a), x = simd_cross(y, v3(0, 0, 1));
    block(B, at(a), x, y, v3(R * sinf(PI / n / 2), t / 2, .5f));
  }
  for (int i = 0; i <= n; i++) {
    float a = PI * i / n;
    f3 r = rad(a), d = simd_cross(r, v3(0, 0, 1));
    uint32_t p = i, q = i + 1;
    if (i == n) {
      q = n;
      p = 0;
      d = -d;
    }
    if (i == 0) p = 0;
    bed(B, p, q, at(a), d, r, t / 2, .5f, 2.f);
    if (simd_dot(B.body[q].c - at(a), d) < 0) B.joint.back().n = -d, B.joint.back().v = simd_cross(-d, r);
  }
  return B;
}
static float farthest(const Collapse& C, const Bay& B) {
  float f = 0;
  for (size_t i = 1; i < B.body.size(); i++) f = std::max(f, simd_length(C.x[i] - B.body[i].c));
  return f;
}
static double energy(const Collapse& C, const Bay& B) {
  double e = 0;
  for (size_t i = 1; i < B.body.size(); i++) e += (C.x[i].y - B.body[i].c.y) * B.body[i].mass * 9.81;
  return e;
}
static Bay wall(int nx, int ny, int nz, float jitter) {  // running bond, one or more bricks thick
  Bay B = empty();
  const float L = .8f, H = .4f, D = .5f;
  std::vector<std::vector<uint32_t>> row(ny);
  std::vector<std::array<float, 2>> span(1);
  std::vector<int> lay(1);
  for (int j = 0; j < ny; j++)
    for (int k = 0; k < nz; k++)
      for (int i = 0; i <= nx; i++) {
        float a = (i - (((j + k) & 1) ? .5f : 0)) * L, b = a + L;
        a = std::max(a, 0.f);
        b = std::min(b, nx * L);
        if (b - a < .1f) continue;
        float rho = 2300 * (1 + jitter * (((i * 7 + j * 13 + k * 5) % 11) / 10.f));
        block(B, v3((a + b) / 2, (j + .5f) * H, (k + .5f) * D), v3(1, 0, 0), v3(0, 1, 0), v3((b - a) / 2, H / 2, D / 2),
              rho);
        span.push_back({a, b});
        lay.push_back(j * 100 + k);
        row[j].push_back((uint32_t)B.body.size() - 1);
      }
  for (uint32_t b : row[0])
    bed(B, 0, b, v3(B.body[b].c.x, 0, B.body[b].c.z), v3(0, 1, 0), v3(1, 0, 0), (span[b][1] - span[b][0]) / 2, D / 2);
  for (uint32_t a = 1; a < B.body.size(); a++)
    for (uint32_t b = a + 1; b < B.body.size(); b++) {
      int ja = lay[a] / 100, ka = lay[a] % 100, jb = lay[b] / 100, kb = lay[b] % 100;
      float lo = std::max(span[a][0], span[b][0]), hi = std::min(span[a][1], span[b][1]);
      f3 ca = B.body[a].c, cb = B.body[b].c;
      if (jb == ja + 1 && ka == kb && hi - lo > .02f)
        bed(B, a, b, v3((lo + hi) / 2, jb * H, ca.z), v3(0, 1, 0), v3(1, 0, 0), (hi - lo) / 2, D / 2);
      if (ja == jb && kb == ka + 1 && hi - lo > .02f)
        bed(B, a, b, v3((lo + hi) / 2, ca.y, kb * D), v3(0, 0, 1), v3(1, 0, 0), (hi - lo) / 2, H / 2);
      if (ja == jb && ka == kb && fabsf(lo - hi) < .01f)
        bed(B, a, b, v3(lo, ca.y, ca.z), v3(cb.x > ca.x ? 1 : -1, 0, 0), v3(0, 1, 0), H / 2, D / 2);
    }
  for (Joint& j : B.joint) {
    j.pull = 1e5f * j.area;
    j.shear = 1.5e5f * j.area;
  }
  return B;
}
int known(bool print) {
  int bad = 0;
  auto say = [&](const char* what, bool ok, double got) {
    if (!ok) bad++;
    if (print || !ok) printf("  %-66s %s (%.4f)\n", what, ok ? "ok" : "WRONG", got);
  };
  {
    Bay B = empty();
    for (int i = 0; i < 20; i++) block(B, v3(0, .5f + i, 0), v3(1, 0, 0), v3(0, 1, 0), v3(.5f, .5f, .5f));
    for (int i = 0; i < 20; i++) bed(B, i, i + 1, v3(0, (float)i, 0), v3(0, 1, 0), v3(1, 0, 0), .5f, .5f);
    Balance S = balance(B, 400, 1e-6f);
    double foot = 0;
    for (int k = 0; k < 4; k++) foot += S.f[0][k];
    say("a tower of 20 cubes: the lowest bed carries all", fabs(foot / (20 * 2300 * 9.81) - 1) < .002,
        foot / (20 * 2300 * 9.81));
    Collapse C(B, S, {}, 1);
    for (int i = 0; i < 120; i++) C.step(1 / 60.f, 4);
    say("the tower stands for two seconds", farthest(C, B) < .002f, farthest(C, B));
    Collapse D(B, Balance(), {}, 1);
    for (int i = 0; i < 180; i++) D.step(1 / 60.f, 4);
    say("the tower finds its balance when it starts from nothing", farthest(D, B) < .03f, farthest(D, B));
  }
  {
    Bay B = empty();
    block(B, v3(0, 5, 0), v3(1, 0, 0), v3(0, 1, 0), v3(.3f, .2f, .4f));
    Collapse C(B, Balance(), {}, 1);
    C.remove(0);
    C.step(1 / 60.f, 4);
    for (int i = 0; i < 29; i++) C.step(1 / 60.f, 4);
    say("free fall for half a second", fabsf(5 - C.x[1].y - .5f * 9.81f * .25f) < .02f, 5 - C.x[1].y);
    for (int i = 0; i < 180; i++) C.step(1 / 60.f, 4);
    say("a fallen block lies on the floor", fabsf(C.x[1].y - .2f) < .01f && C.fastest < .01f, C.x[1].y);
  }
  for (int s = 0; s < 2; s++) {
    float a = atanf(.6f) + (s ? .06f : -.06f);
    Bay B = empty();
    f3 n = v3(sinf(a), cosf(a), 0), u = v3(cosf(a), -sinf(a), 0);
    block(B, v3(0, 20, 0), u, n, v3(6, .5f, 2));
    B.body[1].fixed = true;
    block(B, v3(0, 20, 0) + n * .701f, u, n, v3(.3f, .2f, .3f));
    block(B, v3(0, 40, 6), u, n, v3(.3f, .2f, .3f));
    Collapse C(B, Balance(), {}, 1);
    C.put(2, C.x[2] + u * .06f);
    for (int i = 0; i < 60; i++) C.step(1 / 60.f, 4);
    float l = simd_dot(C.x[2] - B.body[2].c, u) - .06f;
    say(s ? "a block slides on a slope that is too steep" : "friction holds a block on a slope",
        s ? l > .15f : l < .02f, l);
  }
  {
    Bay B = empty();
    for (int k = 0; k < 5; k++) block(B, v3(0, .5f + k * 1.05f, 0), v3(1, 0, 0), v3(0, 1, 0), v3(.5f, .5f, .5f));
    Collapse C(B, Balance(), {}, 1);
    for (int k = 1; k < 6; k++) C.put(k, C.x[k] + v3(.06f * k, 0, 0));
    double e0 = energy(C, B), top = e0;
    for (int i = 0; i < 480; i++) {
      C.step(1 / 60.f, 4);
      top = std::max(top, energy(C, B));
    }
    say("loose cubes that lean over do not gain energy", top <= e0 + 200, top - e0);
    say("and they come to rest", C.fastest < .001f, C.fastest);
  }
  for (int s = 0; s < 3; s++) {
    Bay B = wall(8, s == 1 ? 40 : 12, s == 2 ? 3 : 1, .5f);
    Balance S = balance(B, 600, 1e-6f);
    say("a brick wall: all of its weight is carried", S.missing < 1e-4, S.missing);
    Collapse C(B, S, {}, 1);
    float m = 0;
    for (int i = 0; i < 180; i++) {
      C.step(1 / 60.f, 4);
      m = std::max(m, C.motion * 1e6f);
    }
    char t[99];
    snprintf(t, 99, "a wall of %zu bricks stands; %d cracks, most motion %.2f J", B.body.size() - 1, C.cracked, m);
    say(t, farthest(C, B) < .003f && C.cracked == 0 && m < 1, farthest(C, B));
  }
  for (int s = 0; s < 2; s++) {
    float t = s ? .100f : .116f;
    Bay B = arch(t, 40);
    Balance S = balance(B, 6000, 1e-5f);
    say(s ? "theory: a round arch of 10.0 % thickness has no balance"
          : "theory: a round arch of 11.6 % thickness stands",
        s ? S.missing > 5e-4 : S.missing < 3e-4, S.missing);
    Collapse C(B, S, {}, 1);
    for (int i = 0; i < 240; i++) C.step(1 / 60.f, 4);
    float f = farthest(C, B);
    say(s ? "  and it falls" : "  and it keeps standing", s ? f > .5f : f < .03f, f);
  }
  {
    // 400 cubes fly into a brick wall, a third of them at 30 m/s, and a third shoots down at the floor: beds that
    // break, stones that hit each other, one thread and many
    struct End {
      std::vector<f3> x;
      std::vector<uint8_t> state;
      size_t hits = 0;
      float low = 9;
    };
    auto shot = [](int threads) {
      Bay B = wall(8, 12, 2, .5f);
      const uint32_t n = (uint32_t)B.body.size();
      for (int i = 0; i < 400; i++)
        block(B,
              v3(.4f + (i % 8) * .8f + .03f * (i % 7), .6f + (i / 8 % 5) * .9f + .02f * (i % 11), -1 - (i / 40) * .5f),
              v3(1, 0, 0), v3(0, 1, 0), v3(.2f, .2f, .2f));
      Collapse C(B, Balance(), {}, threads);
      End e;
      for (uint32_t i = n; i < B.body.size(); i++)
        C.throwAt(i, i % 3 == 0 ? v3(0, 0, 30) : i % 3 == 1 ? v3(0, -30, 8) : v3(0, 0, 8));
      for (int k = 0; k < 120; k++) {
        C.step(1 / 60.f, 4);
        e.hits += C.impacts.size();
        for (size_t i = 1; i < C.x.size(); i++) e.low = std::min(e.low, C.x[i].y);
      }
      e.x = C.x;
      e.state = C.state;
      return e;
    };
    const End a = shot(10);
    int off = 0;
    for (int threads : {7, 1}) {
      const End b = shot(threads);
      off += a.state != b.state || a.hits != b.hits;
      for (size_t i = 0; i < a.x.size(); i++) off += memcmp(&a.x[i], &b.x[i], 12) != 0;
    }
    say("flying stones break a wall in the same way with 10, 7 and 1 threads", off == 0, off);
    say("  many beds of the wall are open", std::count(a.state.begin(), a.state.end(), 2) > 100,
        std::count(a.state.begin(), a.state.end(), 2));
    say("  no stone dives into the floor", a.low > .18f, a.low);
  }
  {  // the mortar still holds this piece of a wall together, so its whole weight stands on the lowest bricks
    Bay B = wall(4, 6, 2, .5f);
    const f3 up = v3(0, 3, 0);
    std::erase_if(B.joint, [](const Joint& j) { return j.a == 0; });
    for (Joint& j : B.joint) j.p += up;
    for (Box& o : B.box) o.c += up;
    for (size_t i = 1; i < B.body.size(); i++) B.body[i].c += up;
    Collapse C(B, Balance(), {}, 10);
    for (uint32_t i = 1; i < B.body.size(); i++) C.throwAt(i, v3(0, -25, 0));
    float low = 9;
    for (int k = 0; k < 120; k++) {
      C.step(1 / 60.f, 4);
      for (size_t i = 1; i < C.x.size(); i++) low = std::min(low, C.x[i].y);
    }
    say("a piece of a wall hits the floor at 25 m/s and does not sink in", low > .18f, low);
  }
  return bad;
}
