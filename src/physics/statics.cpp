#include "statics.h"
#include "springs.h"
#include <chrono>
static double now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static const double SHARE = .1, SIGMA = 12, OVER = 1.6, G0 = 9.81, E = 6e9;  // limestone with lime mortar, Pa

// The search uses a tenth of the mortar and half of what cramps and pegs can hold, so that the balance has a reserve.
// Splitting method. One half solves the blocks as if every bed were a spring that can pull and push (a linear system
// with a fixed matrix);
// the other half puts each bed back within what stone and mortar can do. Both halves agree at the end.
Balance balance(const Bay& B, int rounds, float goal, const Balance* start, bool print) {
  Balance R;
  double t0 = now();
  static Pool pool(9);
  pool.wake();
  Springs<double> S(B, pool, E);
  const size_t m = B.joint.size();
  const int n = S.n;
  for (size_t j = 0; j < m; j++) {
    Spring& s = S.bed[j];
    const Joint& g = B.joint[j];
    double share = g.pull <= 1.01e5 * g.area ? SHARE : .5;
    s.hold *= share;
    s.shear *= share;
    s.mu *= .85;
    if (start && start->f.size() == m)
      for (int k = 0; k < 7; k++) s.z[k] = start->f[j][k];
  }
  double t1 = now();
  if (!S.assemble([](uint32_t, double* D) {
        for (int k = 0; k < 6; k++) D[k * 7] = 1;
      })) {
    fprintf(stderr, "the matrix of the springs cannot be factored\n");
    pool.rest();
    return R;
  }
  R.factor = now() - t1;
  if (print)
    printf(
        "    %d blocks; the matrix has %d parts in %d levels, widest %d stones, %.1f GB, set up in %.1f s, factored in "
        "%.1f s\n",
        n, S.cut->parts, S.cut->depth, S.cut->widest, S.cut->bytes() / 1e9, t1 - t0, R.factor),
        fflush(stdout);
  std::vector<double> load((size_t)n * 6, 0);
  for (int c = 0; c < n; c++) {
    double W = B.body[S.stone[c]].mass * G0;
    load[6 * (size_t)c + 1] = -(1 + SIGMA) * W;
    R.weight += W;
  }
  auto check = [&] {  // forces on each block with what the beds really give
    std::vector<double> off(n);
    R.loose.assign(B.body.size(), 0);
    pool.run(n, 256, [&](int s0, int e0) {
      for (int c = s0; c < e0; c++) {
        uint32_t i = S.stone[c];
        d3 F = {0, -B.body[i].mass * G0, 0};
        for (uint32_t t = S.first[i]; t < S.first[i + 1]; t++) {
          const Spring& s = S.bed[S.item[t]];
          d3 P = s.n * (s.z[0] + s.z[1] + s.z[2] + s.z[3]) + s.u * s.z[4] + s.v * s.z[5];
          F += s.b == i ? P : -P;
        }
        off[c] = simd_length(F);
        R.loose[i] = (float)off[c];
      }
    });
    R.missing = R.worst = 0;
    for (int c = 0; c < n; c++) {
      R.missing += off[c];
      R.worst = std::max(R.worst, off[c] / (B.body[S.stone[c]].mass * G0 + 500));
    }
    R.missing /= R.weight;
  };
  S.start(SIGMA);
  for (int it = 0; it < rounds; it++) {
    S.round(load.data(), SIGMA, OVER);
    R.rounds = it + 1;
    if (it % 25 == 24 || it + 1 == rounds) {
      check();
      if (print)
        printf("    round %4d: %.4f %% of the weight not yet carried, worst block %.3f of its weight, %.1f s\n", it + 1,
               R.missing * 100, R.worst, now() - t0),
            fflush(stdout);
      if (R.missing < goal) break;
    }
  }
  R.f.resize(m);
  for (size_t j = 0; j < m; j++) {
    const Spring& s = S.bed[j];
    for (int k = 0; k < 7; k++) R.f[j][k] = (float)s.z[k];
    if (!s.a && s.mu > 0) R.ground += s.n.y * (s.z[0] + s.z[1] + s.z[2] + s.z[3]) + s.u.y * s.z[4] + s.v.y * s.z[5];
  }
  R.seconds = now() - t0;
  pool.rest();
  return R;
}
Balance balanceWithCramps(Bay& B, int& cramps, bool print, int first) {
  Balance R;
  cramps = 0;
  double sec = 0;
  int rounds = 0;
  for (int pass = 0; pass < 7; pass++) {
    R = balance(B, pass ? 260 : first, 2e-6f, pass ? &R : nullptr, print && B.body.size() > 60000);
    sec += R.seconds;
    rounds += R.rounds;
    int add = 0;
    for (Joint& q : B.joint) {
      if (!q.a || q.mu == 0) continue;
      float need = 0;
      for (uint32_t b : {q.a, q.b}) {
        const Body& m = B.body[b];
        if (!m.fixed && R.loose[b] > .04f * m.mass * 9.81f + 20)
          need = std::max(need, std::min(m.mass, 1500.f) * 400 + 4 * R.loose[b]);
      }
      if (need > q.pull) {
        q.pull = std::max(q.pull, need);
        q.shear = std::max(q.shear, need);
        add++;
      }
    }
    cramps += add;
    if (print)
      printf("    pass %d: %.5f %% not carried, worst block %.4f of its weight, %d beds get cramps\n", pass,
             R.missing * 100, R.worst, add),
          fflush(stdout);
    if (!add) break;
  }
  R.seconds = sec;
  R.rounds = rounds;
  return R;
}
