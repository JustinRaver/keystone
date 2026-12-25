// Blocks that move. The beds between them are springs as stiff as the stone; they push and rub, and pull only as far as
// mortar holds.
// All beds and all masses are solved together for each short time step, so that a load that changes is felt in the
// whole building at once.
// Loose stones that hit each other are solved one contact after the other.
#pragma once
#include "springs.h"
#include "statics.h"
#include <memory>
#include <string>

// J, kg
struct Impact {
  f3 p;
  float energy, mass;
};
class Collapse {
 public:
  Collapse(const Bay& b, const Balance& start, const std::vector<Box>& around, int threads = 10);
  ~Collapse();
  void remove(uint32_t body);
  std::string about() const;
  void step(float dt, int substeps);
  // state of each body: place of the centre of mass, turn since the start
  std::vector<f3> x;
  std::vector<simd_quatf> q;
  std::vector<uint8_t> gone;
  simd_float4x4 place(uint32_t b) const {
    simd_float4x4 m = simd_matrix4x4(q[b]);
    f3 t = x[b] - simd_act(q[b], B.body[b].c);
    m.columns[3] = simd_make_float4(t, 1);
    return m;
  }
  bool moved(uint32_t b, float d = .002f) const {
    return gone[b] || simd_length(x[b] - B.body[b].c) > d || simd_length(q[b].vector.xyz) > d * .5f;
  }
  f3 speed(uint32_t b) const { return simd_float(V[b].v); }
  f3 turn(uint32_t b) const { return simd_float(V[b].w); }
  // for tests
  void put(uint32_t b, f3 at) {
    X[b] = simd_double(at);
    x[b] = at;
    quiet = false;
  }
  void throwAt(uint32_t b, f3 speed) {
    V[b].v = simd_double(speed);
    quiet = false;
  }
  std::vector<Bed> forces() const;  // present forces in the beds, N
  std::vector<uint8_t> state;       // of each bed: 0 whole, 1 cracked, 2 open
  std::vector<Impact> impacts;      // of the last step
  int cracked = 0, open = 0, loose = 0, touching = 0, rounds = 0;
  float fastest = 0, time = 0, motion = 0;
  double tMatrix = 0, tRounds = 0, tHit = 0, tTouch = 0;
  bool quiet = false, back = false;

 private:
  // contact of two loose stones; f: impulses; speed: with which they meet for the first time
  struct Con {
    f3 n, u, v, rA, rB;
    float du[4], dv[4], s[4], f[4], tu, tv, tw, K[21], mu, spin, speed;
    uint32_t a, b, joint;
    uint8_t count, fresh;
    float force() const { return f[0] + f[1] + f[2] + f[3]; }
    bool floor() const { return !(joint >> 31); }
  };
  struct Motion {
    d3 v, w;
  };
  struct Vel {
    f3 v, w;
  };
  struct Mass {
    simd_float3x3 I;
    float im;
  };
  bool part(float h);
  void springs(double h);
  void measure(size_t j);
  void prepare(Con& c);
  void colour();
  void warm(Con& c);
  void solve(Con& c, float h);
  void settle(Con& c, float share, float most = .0015f);
  void contacts(float dt);
  bool hit(const Box& a, const Box& b, Con& c) const;
  Box at(const Box& b) const;
  const Bay& B;
  std::unique_ptr<Pool> pool;
  std::unique_ptr<Springs<float>> S;
  std::vector<std::array<double, 7>> rest;
  std::vector<double> load;
  std::vector<d3> X, X0;
  std::vector<simd_quatd> Q, Q0;
  std::vector<Motion> V;
  std::vector<simd_double3x3> I0;
  std::vector<Con> touch, old;
  std::vector<Vel> vel;
  std::vector<Mass> mass;
  std::vector<f3> dx, dr;
  std::vector<simd_float3x3> Iinv0;
  std::vector<uint8_t> isLoose;
  std::vector<std::vector<Con*>> colours;
  std::vector<Box> fixedBox;
  std::vector<uint32_t> cellStart, cellItem;
  f3 gridO;
  int gx = 0, gy = 0, gz = 0;
};
