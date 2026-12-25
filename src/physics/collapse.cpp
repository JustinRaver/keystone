#include "collapse.h"
#include <chrono>
#include <cstring>
#include <unordered_map>
static double now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static const double E = 6e9, SIGMA = 1.5, OVER = 1.6, TOL = 2e-5;
static const int ROUNDS = 60;
static const float GR = 9.81f, CELL = 1.1f, MARGIN = .02f, BETA = .2f, LIMIT = 45;  // LIMIT: of the speed, m/s
static inline int tri(int r, int c) { return r >= c ? r * (r + 1) / 2 + c : c * (c + 1) / 2 + r; }

Collapse::~Collapse() {}
std::string Collapse::about() const {
  char t[200];
  snprintf(t, 200, "%d parts in %d levels, widest %d stones, %.0f MB", S->cut->parts, S->cut->depth, S->cut->widest,
           S->cut->bytes() / 1e6);
  return t;
}

Collapse::Collapse(const Bay& b, const Balance& start, const std::vector<Box>& around, int threads)
    : B(b), pool(new Pool(threads)), S(new Springs<float>(b, *pool, E)), fixedBox(around) {
  size_t n = B.body.size(), m = B.joint.size();
  x.resize(n);
  X.resize(n);
  I0.resize(n);
  q.assign(n, simd_quaternion(0.f, 0.f, 0.f, 1.f));
  Q.assign(n, simd_quaternion(0., 0., 0., 1.));
  gone.assign(n, 0);
  V.assign(n, {{0, 0, 0}, {0, 0, 0}});
  vel.resize(n);
  mass.resize(n);
  dx.assign(n, v3(0, 0, 0));
  dr = dx;
  Iinv0.resize(n);
  for (size_t i = 0; i < n; i++) {
    const Body& o = B.body[i];
    x[i] = o.c;
    X[i] = simd_double(o.c);
    if (o.fixed || !i) {
      mass[i].im = 0;
      Iinv0[i] = simd_diagonal_matrix(v3(0, 0, 0));
    } else {
      mass[i].im = 1 / o.mass;
      simd_float3x3 I = o.I;
      float t = (I.columns[0].x + I.columns[1].y + I.columns[2].z) * .02f;
      for (int k = 0; k < 3; k++) I.columns[k][k] += t;
      Iinv0[i] = simd_inverse(I);
      I0[i] = simd_matrix(simd_double(I.columns[0]), simd_double(I.columns[1]), simd_double(I.columns[2]));
    }
    mass[i].I = Iinv0[i];
  }
  state.assign(m, 0);
  isLoose.assign(n, 1);
  isLoose[0] = 0;
  rest.assign(m, {});
  load.resize((size_t)S->n * 6);
  // the bed is as short as its force makes it
  for (size_t j = 0; j < m; j++) {
    Spring& s = S->bed[j];
    isLoose[s.a] = isLoose[s.b] = 0;
    if (!start.f.empty())
      for (int i = 0; i < 7; i++) {
        s.z[i] = start.f[j][i];
        rest[j][i] = -s.z[i] / s.k(i);
      }
  }
}
void Collapse::remove(uint32_t b) {
  if (!b || gone[b]) return;
  gone[b] = 1;
  mass[b].im = 0;
  mass[b].I = simd_diagonal_matrix(v3(0, 0, 0));
  V[b] = {{0, 0, 0}, {0, 0, 0}};
  for (uint32_t t = S->first[b]; t < S->first[b + 1]; t++) {
    uint32_t j = S->item[t];
    Spring& s = S->bed[j];
    if (state[j] == 2) continue;
    state[j] = 2;
    s.open = true;
    open++;
    isLoose[s.a] = isLoose[s.b] = 1;
  }
  isLoose[0] = 0;
  quiet = false;
}
std::vector<Bed> Collapse::forces() const {
  std::vector<Bed> f(S->bed.size());
  for (size_t j = 0; j < f.size(); j++)
    for (int k = 0; k < 7; k++) f[j][k] = state[j] == 2 ? 0 : (float)S->bed[j].z[k];
  return f;
}

// Where a bed is now, and how far it is from the shape in which it carries nothing
void Collapse::measure(size_t j) {
  Spring& s = S->bed[j];
  const Joint& g = B.joint[j];
  const simd_quatd qa = Q[s.a], qb = Q[s.b];
  const d3 p = simd_double(g.p);
  s.n = simd_act(qa, simd_double(g.n));
  s.u = simd_act(qa, simd_double(g.u));
  s.v = simd_act(qa, simd_double(g.v));
  s.rA = s.a ? simd_act(qa, p - simd_double(B.body[s.a].c)) : p;
  s.rB = simd_act(qb, p - simd_double(B.body[s.b].c));
  d3 d = X[s.b] + s.rB - (s.a ? X[s.a] : d3{0, 0, 0}) - s.rA;
  simd_quatd rel = simd_mul(qb, simd_inverse(qa));
  d3 t = 2 * rel.vector.xyz * (rel.vector.w < 0 ? -1. : 1.);
  double G[7];
  strain(s, d, t, G);
  auto& r = rest[j];
  if (s.slid) {
    for (int k = 4; k < 7; k++) r[k] = -s.z[k] / s.k(k) - G[k];
    s.slid = false;
  }
  for (int k = 0; k < 7; k++) s.e[k] = G[k] + r[k];
  double gap = std::max({G[0], G[1], G[2], G[3]}), close = std::min({G[0], G[1], G[2], G[3]}),
         slip = sqrt(G[4] * G[4] + G[5] * G[5]), size = std::min(g.hu, g.hv);
  if (state[j] == 1 &&
      (close > .012 || (g.mu > 0 && slip > std::max(.04, .5 * size)) || simd_length(t) > .22 || gap > .12)) {
    state[j] = 2;
    s.open = true;
    for (uint32_t i : {s.a, s.b}) __atomic_store_n(&isLoose[i], 1, __ATOMIC_RELAXED);
  }
}
// One time step for everything that beds hold together. Two halves that must agree: springs and masses (one large
// linear system), and what each bed can bear
void Collapse::springs(double h) {
  double t0 = now();
  pool->run((int)S->bed.size(), 128, [&](int s, int e) {
    for (int j = s; j < e; j++)
      if (state[j] < 2) measure(j);
  });
  const double wm = (1 + SIGMA) / (h * h);
  auto inertia = [&](uint32_t i) {
    simd_double3x3 R = simd_matrix3x3(Q[i]);
    return simd_mul(R, simd_mul(I0[i], simd_transpose(R)));
  };
  if (!S->assemble([&](uint32_t i, double* D) {
        simd_double3x3 I = inertia(i);
        for (int k = 0; k < 3; k++) {
          D[k * 7] = B.body[i].mass * wm;
          for (int y = 0; y < 3; y++) D[(k + 3) * 6 + 3 + y] = I.columns[k][y] * wm;
        }
      })) {
    fprintf(stderr, "the matrix of the moving stones cannot be factored\n");
    return;
  }
  double t1 = now();
  tMatrix += t1 - t0;
  double* L = load.data();
  pool->run(S->n, 256, [&](int s, int e) {
    for (int c = s; c < e; c++) {
      uint32_t i = S->stone[c];
      d3 F = V[i].v * (B.body[i].mass * wm * h), T = simd_mul(inertia(i), V[i].w) * (wm * h);
      for (int k = 0; k < 3; k++) {
        L[6 * c + k] = F[k];
        L[6 * c + 3 + k] = T[k];
      }
    }
  });
  S->start(SIGMA);
  for (int it = 0; it < ROUNDS; it++) {
    auto r = S->round(L, SIGMA, OVER);
    rounds++;
    if (it > 2 && r.change < TOL * TOL * r.size) break;
  }
  tRounds += now() - t1;
}

// Relative motion of two loose stones, seen from their contact: how it answers to a push. Order: push n, slide u, slide
// v, tilt u, tilt v, twist n
void Collapse::prepare(Con& c) {
  const simd_float3x3 &IA = mass[c.a].I, &IB = mass[c.b].I;
  float im = mass[c.a].im + mass[c.b].im;
  const f3 ax[6] = {c.n, c.u, c.v, c.u, c.v, c.n};
  f3 P[6], R[6], IP[6], IR[6];
  for (int i = 0; i < 6; i++) {
    if (i < 3) {
      P[i] = simd_cross(c.rA, ax[i]);
      R[i] = simd_cross(c.rB, ax[i]);
    } else P[i] = R[i] = ax[i];
    IP[i] = simd_mul(IA, P[i]);
    IR[i] = simd_mul(IB, R[i]);
  }
  for (int r = 0; r < 6; r++)
    for (int k = 0; k <= r; k++)
      c.K[tri(r, k)] = simd_dot(P[r], IP[k]) + simd_dot(R[r], IR[k]) + (r == k && r < 3 ? im : 0);
}
// many threads push against the ground at the same time, so nobody writes to it
static inline void push(const f3& P, const f3& H, const f3& rA, const f3& rB, f3& va, f3& wa, f3& vb, f3& wb,
                        const simd_float3x3& IA, const simd_float3x3& IB, float ma, float mb) {
  if (ma > 0) {
    va -= P * ma;
    wa -= simd_mul(IA, simd_cross(rA, P) + H);
  }
  if (mb > 0) {
    vb += P * mb;
    wb += simd_mul(IB, simd_cross(rB, P) + H);
  }
}
void Collapse::warm(Con& c) {
  float N = 0, mu = 0, mv = 0;
  for (int k = 0; k < c.count; k++) {
    N += c.f[k];
    mu += c.f[k] * c.dv[k];
    mv -= c.f[k] * c.du[k];
  }
  Vel &a = vel[c.a], &b = vel[c.b];
  push(c.n * N + c.u * c.tu + c.v * c.tv, c.u * mu + c.v * mv + c.n * c.tw, c.rA, c.rB, a.v, a.w, b.v, b.w, mass[c.a].I,
       mass[c.b].I, mass[c.a].im, mass[c.b].im);
}
void Collapse::solve(Con& c, float h) {
  Vel &a = vel[c.a], &b = vel[c.b];
  f3 dv = b.v + simd_cross(b.w, c.rB) - a.v - simd_cross(a.w, c.rA), dw = b.w - a.w;
  float r[6] = {simd_dot(dv, c.n), simd_dot(dv, c.u), simd_dot(dv, c.v),
                simd_dot(dw, c.u), simd_dot(dw, c.v), simd_dot(dw, c.n)};
  const float* K = c.K;
  const float inv = 1 / h;
  f3 px = dx[c.b] + simd_cross(dr[c.b], c.rB) - dx[c.a] - simd_cross(dr[c.a], c.rA), pr = dr[c.b] - dr[c.a];
  float g[3] = {simd_dot(px, c.n), simd_dot(pr, c.u), simd_dot(pr, c.v)};
  float vn = r[0], wu = r[3], wv = r[4], N = 0, mu = 0, mv = 0;
  const float k00 = K[0], k03 = K[tri(3, 0)], k04 = K[tri(4, 0)], k33 = K[tri(3, 3)], k34 = K[tri(4, 3)],
              k44 = K[tri(4, 4)];
  for (int it = 0; it < 3; it++)
    for (int k = 0; k < c.count; k++) {
      // a gap may close
      float U = c.dv[k], W = -c.du[k], a0 = k00 + k03 * U + k04 * W, a3 = k03 + k33 * U + k34 * W,
            a4 = k04 + k34 * U + k44 * W, m = a0 + a3 * U + a4 * W,
            want = vn + wu * U + wv * W + std::max(0.f, c.s[k] + g[0] + g[1] * U + g[2] * W) * inv;
      float d = -want / (m + 1e-12f), o = c.f[k];
      c.f[k] = std::max(0.f, o + d);
      d = c.f[k] - o;
      vn += a0 * d;
      wu += a3 * d;
      wv += a4 * d;
      N += d;
      mu += d * U;
      mv += d * W;
    }
  float w1 = r[1] + K[tri(1, 0)] * N + K[tri(3, 1)] * mu + K[tri(4, 1)] * mv,
        w2 = r[2] + K[tri(2, 0)] * N + K[tri(3, 2)] * mu + K[tri(4, 2)] * mv,
        w5 = r[5] + K[tri(5, 0)] * N + K[tri(5, 3)] * mu + K[tri(5, 4)] * mv, z1 = 0, z2 = 0;
  float p = K[tri(1, 1)], s = K[tri(2, 1)], t = K[tri(2, 2)], det = p * t - s * s;
  if (det > 1e-20f) {
    z1 = (-w1 * t + w2 * s) / det;
    z2 = (w1 * s - w2 * p) / det;
  }
  float z5 = -(w5 + K[tri(5, 1)] * z1 + K[tri(5, 2)] * z2) / (K[tri(5, 5)] + 1e-12f);
  float S = 0;
  for (int k = 0; k < c.count; k++) S += c.f[k];
  float cap = c.mu * S, tu = c.tu + z1, tv = c.tv + z2, l = sqrtf(tu * tu + tv * tv);
  if (l > cap) {
    tu *= cap / l;
    tv *= cap / l;
  }
  float tw = clampf(c.tw + z5, -cap * c.spin, cap * c.spin);
  z1 = tu - c.tu;
  z2 = tv - c.tv;
  z5 = tw - c.tw;
  c.tu = tu;
  c.tv = tv;
  c.tw = tw;
  push(c.n * N + c.u * z1 + c.v * z2, c.u * mu + c.v * mv + c.n * z5, c.rA, c.rB, a.v, a.w, b.v, b.w, mass[c.a].I,
       mass[c.b].I, mass[c.a].im, mass[c.b].im);
}
// Places only: move two stones that overlap a part of the way apart
void Collapse::settle(Con& c, float share, float most) {
  f3 &xa = dx[c.a], &ta = dr[c.a], &xb = dx[c.b], &tb = dr[c.b];
  f3 px = xb + simd_cross(tb, c.rB) - xa - simd_cross(ta, c.rA), pr = tb - ta;
  float g0 = simd_dot(px, c.n), g1 = simd_dot(pr, c.u), g2 = simd_dot(pr, c.v), z0 = 0, z3 = 0, z4 = 0;
  const float* K = c.K;
  for (int k = 0; k < c.count; k++) {
    float U = c.dv[k], W = -c.du[k], s = c.s[k] + g0 + g1 * U + g2 * W;
    if (s > -.0004f) continue;
    float a0 = K[0] + K[tri(3, 0)] * U + K[tri(4, 0)] * W, a3 = K[tri(3, 0)] + K[tri(3, 3)] * U + K[tri(4, 3)] * W,
          a4 = K[tri(4, 0)] + K[tri(4, 3)] * U + K[tri(4, 4)] * W,
          d = std::min(most, -(s + .0004f) * share) / (a0 + a3 * U + a4 * W + 1e-12f);
    g0 += a0 * d;
    g1 += a3 * d;
    g2 += a4 * d;
    z0 += d;
    z3 += d * U;
    z4 += d * W;
  }
  if (z0 > 0)
    push(c.n * z0, c.u * z3 + c.v * z4, c.rA, c.rB, xa, ta, xb, tb, mass[c.a].I, mass[c.b].I, mass[c.a].im,
         mass[c.b].im);
}

Box Collapse::at(const Box& b) const {
  if (!b.body) return b;
  Box r = b;
  const simd_quatf& t = q[b.body];
  r.c = x[b.body] + simd_act(t, b.c - B.body[b.body].c);
  r.x = simd_act(t, b.x);
  r.y = simd_act(t, b.y);
  r.z = simd_act(t, b.z);
  return r;
}
// Two boxes: the direction in which they overlap least, then the corners of the shared face
bool Collapse::hit(const Box& A, const Box& C, Con& c) const {
  const f3 a[3] = {A.x, A.y, A.z}, b[3] = {C.x, C.y, C.z};
  const float ha[3] = {A.h.x, A.h.y, A.h.z}, hb[3] = {C.h.x, C.h.y, C.h.z};
  f3 d = C.c - A.c;
  float R[3][3], Q[3][3];
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++) {
      R[i][j] = simd_dot(a[i], b[j]);
      Q[i][j] = fabsf(R[i][j]) + 1e-5f;
    }
  float best = -1e9f;
  int kind = 0, ia = 0, ib = 0;
  f3 n = v3(0, 1, 0);
  for (int i = 0; i < 3; i++) {
    float t = simd_dot(d, a[i]), s = fabsf(t) - ha[i] - hb[0] * Q[i][0] - hb[1] * Q[i][1] - hb[2] * Q[i][2];
    if (s > MARGIN) return false;
    if (s > best) {
      best = s;
      kind = 0;
      ia = i;
      n = t < 0 ? -a[i] : a[i];
    }
  }
  for (int j = 0; j < 3; j++) {
    float t = simd_dot(d, b[j]), s = fabsf(t) - hb[j] - ha[0] * Q[0][j] - ha[1] * Q[1][j] - ha[2] * Q[2][j];
    if (s > MARGIN) return false;
    if (s > best + .001f) {
      best = s;
      kind = 1;
      ib = j;
      n = t < 0 ? -b[j] : b[j];
    }
  }
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++) {
      f3 m = simd_cross(a[i], b[j]);
      float l = simd_length(m);
      if (l < .05f) continue;
      m /= l;
      float t = simd_dot(d, m), ra = 0, rb = 0;
      for (int k = 0; k < 3; k++) ra += ha[k] * fabsf(simd_dot(a[k], m)), rb += hb[k] * fabsf(simd_dot(b[k], m));
      float s = fabsf(t) - ra - rb;
      if (s > MARGIN) return false;
      if (s > best + .008f) {
        best = s;
        kind = 2;
        ia = i;
        ib = j;
        n = t < 0 ? -m : m;
      }
    }
  f3 pts[8];
  float sep[8];
  int np = 0;
  if (kind == 2) {
    f3 pa = A.c, pb = C.c;
    for (int k = 0; k < 3; k++) {
      if (k != ia) pa += a[k] * (simd_dot(a[k], n) > 0 ? ha[k] : -ha[k]);
      if (k != ib) pb += b[k] * (simd_dot(b[k], n) > 0 ? -hb[k] : hb[k]);
    }
    f3 w = pa - pb;
    float ee = simd_dot(a[ia], b[ib]), p = simd_dot(a[ia], w), s = simd_dot(b[ib], w), den = 1 - ee * ee,
          t = den > 1e-5f ? (ee * s - p) / den : 0;
    t = clampf(t, -ha[ia], ha[ia]);
    float t2 = clampf(s + ee * t, -hb[ib], hb[ib]);
    pts[0] = (pa + a[ia] * t + pb + b[ib] * t2) / 2;
    sep[0] = best;
    np = 1;
  } else {
    const bool fa = kind == 0;
    const f3 *r = fa ? a : b, *o = fa ? b : a;
    const float *hr = fa ? ha : hb, *ho = fa ? hb : ha;
    f3 rc = fa ? A.c : C.c, oc = fa ? C.c : A.c, m = fa ? n : -n;
    int f = fa ? ia : ib, u = (f + 1) % 3, v = (f + 2) % 3;
    int g = 0;
    float q0 = 0;
    for (int k = 0; k < 3; k++) {
      float t = simd_dot(o[k], m);
      if (fabsf(t) > fabsf(q0)) {
        q0 = t;
        g = k;
      }
    }
    int g1 = (g + 1) % 3, g2 = (g + 2) % 3;
    f3 fc = oc - o[g] * (q0 > 0 ? ho[g] : -ho[g]);
    f3 poly[12] = {fc + o[g1] * ho[g1] + o[g2] * ho[g2], fc - o[g1] * ho[g1] + o[g2] * ho[g2],
                   fc - o[g1] * ho[g1] - o[g2] * ho[g2], fc + o[g1] * ho[g1] - o[g2] * ho[g2]};
    int cnt = 4;
    for (int e = 0; e < 4 && cnt; e++) {
      f3 ax = e < 2 ? r[u] : r[v];
      float lim = e < 2 ? hr[u] : hr[v];
      if (e & 1) ax = -ax;
      f3 out[12];
      int k = 0;
      for (int i = 0; i < cnt; i++) {
        f3 p = poly[i], w = poly[(i + 1) % cnt];
        float dp = simd_dot(p - rc, ax) - lim, dw = simd_dot(w - rc, ax) - lim;
        if (dp <= 0) out[k++] = p;
        if ((dp <= 0) != (dw <= 0) && k < 11) out[k++] = p + (w - p) * (dp / (dp - dw));
      }
      cnt = k;
      for (int i = 0; i < k; i++) poly[i] = out[i];
    }
    for (int i = 0; i < cnt && np < 8; i++) {
      float s = simd_dot(poly[i] - rc, m) - hr[f];
      if (s < MARGIN) {
        pts[np] = poly[i] - m * (s / 2);
        sep[np++] = s;
      }
    }
    if (!np) return false;
  }
  c.n = n;
  c.u = norm(fabsf(n.y) < .8f ? simd_cross(v3(0, 1, 0), n) : simd_cross(v3(1, 0, 0), n));
  c.v = simd_cross(n, c.u);
  int pick[4], k = 0;
  if (np <= 4)
    for (k = 0; k < np; k++) pick[k] = k;
  else {
    // four points that span the largest area, the deepest one first
    int p0 = 0;
    for (int i = 1; i < np; i++)
      if (sep[i] < sep[p0]) p0 = i;
    int p1 = p0;
    float m = -1;
    for (int i = 0; i < np; i++) {
      float l = simd_length_squared(pts[i] - pts[p0]);
      if (l > m) {
        m = l;
        p1 = i;
      }
    }
    int p2 = -1, p3 = -1;
    float hi = 1e-6f, lo = -1e-6f;
    for (int i = 0; i < np; i++) {
      float s = simd_dot(simd_cross(pts[p1] - pts[p0], pts[i] - pts[p0]), n);
      if (s > hi) {
        hi = s;
        p2 = i;
      }
      if (s < lo) {
        lo = s;
        p3 = i;
      }
    }
    pick[k++] = p0;
    if (p1 != p0) pick[k++] = p1;
    if (p2 >= 0) pick[k++] = p2;
    if (p3 >= 0) pick[k++] = p3;
  }
  f3 mid = v3(0, 0, 0);
  for (int i = 0; i < k; i++) mid += pts[pick[i]] / (float)k;
  c.count = k;
  float ext = 0;
  for (int i = 0; i < k; i++) {
    f3 e = pts[pick[i]] - mid;
    c.du[i] = simd_dot(e, c.u);
    c.dv[i] = simd_dot(e, c.v);
    c.s[i] = sep[pick[i]];
    ext = std::max(ext, simd_length(e));
  }
  c.spin = .5f * ext + .01f;
  c.rA = mid;
  c.rB = mid;
  return true;
}

void Collapse::contacts(float dt) {
  std::swap(old, touch);
  touch.clear();
  const size_t nb = B.box.size();
  loose = 0;
  for (size_t i = 1; i < B.body.size(); i++) {
    if (!isLoose[i] && !B.body[i].fixed && simd_length_squared(x[i] - B.body[i].c) > 1e-4f) isLoose[i] = 1;
    loose += isLoose[i] && !gone[i] && !B.body[i].fixed;
  }
  if (!loose) return;
  static thread_local std::vector<Box> box;
  box.resize(nb);
  std::vector<f3> lo(nb + fixedBox.size()), hi(lo.size());
  Box* W = box.data();
  f3 *pl = lo.data(), *ph = hi.data();
  auto bounds = [&](const Box& b, f3& l, f3& h) {
    f3 e = simd_abs(b.x) * b.h.x + simd_abs(b.y) * b.h.y + simd_abs(b.z) * b.h.z + MARGIN * .5f;
    l = b.c - e;
    h = b.c + e;
  };
  pool->run((int)nb, 512, [&](int s, int e) {
    for (int i = s; i < e; i++) {
      W[i] = at(B.box[i]);
      bounds(W[i], pl[i], ph[i]);
    }
  });
  for (size_t i = 0; i < fixedBox.size(); i++) bounds(fixedBox[i], lo[nb + i], hi[nb + i]);
  gridO = v3(B.x0 - 14, -1, -34);
  gx = (int)((B.x1 - B.x0 + 28) / CELL) + 1;
  gy = (int)(62 / CELL);
  gz = (int)(68 / CELL);
  size_t cells = (size_t)gx * gy * gz;
  cellStart.assign(cells + 1, 0);
  auto range = [&](size_t i, int* r) {
    f3 a = (lo[i] - gridO) / CELL, b = (hi[i] - gridO) / CELL;
    const int g[3] = {gx, gy, gz};
    for (int k = 0; k < 3; k++) {
      r[k * 2] = std::max(0, std::min(g[k] - 1, (int)floorf(a[k])));
      r[k * 2 + 1] = std::max(0, std::min(g[k] - 1, (int)floorf(b[k])));
    }
  };
  auto skip = [&](size_t i) { return i < nb && gone[B.box[i].body]; };
  size_t total = lo.size();
  for (int pass = 0; pass < 2; pass++) {
    for (size_t i = 0; i < total; i++) {
      if (skip(i)) continue;
      int r[6];
      range(i, r);
      for (int a = r[0]; a <= r[1]; a++)
        for (int b = r[2]; b <= r[3]; b++)
          for (int c = r[4]; c <= r[5]; c++) {
            size_t k = ((size_t)a * gy + b) * gz + c;
            if (pass == 0) cellStart[k + 1]++;
            else cellItem[cellStart[k]++] = (uint32_t)i;
          }
    }
    if (pass == 0) {
      for (size_t k = 0; k < cells; k++) cellStart[k + 1] += cellStart[k];
      cellItem.resize(cellStart[cells]);
    } else {
      for (size_t k = cells; k > 0; k--) cellStart[k] = cellStart[k - 1];
      cellStart[0] = 0;
    }
  }
  // Beds that still hold keep their own contact
  static thread_local std::vector<uint32_t> list;
  list.clear();
  for (size_t i = 0; i < nb; i++) {
    uint32_t b = B.box[i].body;
    if (isLoose[b] && !gone[b] && !B.body[b].fixed) list.push_back((uint32_t)i);
  }
  static thread_local std::vector<std::vector<uint32_t>> partner;
  partner.resize(B.body.size());
  for (auto& p : partner) p.clear();
  for (size_t j = 0; j < S->bed.size(); j++)
    if (state[j] < 2) {
      const Spring& s = S->bed[j];
      partner[s.a].push_back(s.b);
      partner[s.b].push_back(s.a);
    }
  const int grain = std::max(32, (int)list.size() / 60 + 1);
  std::vector<std::vector<Con>> found(list.size() / grain + 1);
  const uint32_t* LI = list.data();
  auto* PA = partner.data();
  auto* FO = found.data();
  pool->run((int)list.size(), grain, [&](int s, int e) {
    // contacts are solved one after the other, so their order must not depend on the threads
    std::vector<Con>& out = FO[s / grain];
    std::vector<uint32_t> seen;
    for (int t = s; t < e; t++) {
      uint32_t i = LI[t], bi = B.box[i].body;
      int r[6];
      range(i, r);
      seen.clear();
      const Box& w = W[i];
      const f3 vb = simd_float(V[bi].v), wb = simd_float(V[bi].w), arm = w.c - x[bi];
      if (lo[i].y < .02f + dt * LIMIT) {
        // the floor holds every stone that could get there in this part, also one that another stone hits on the way:
        // once it is inside, it is too late
        Con c;
        memset((void*)&c, 0, sizeof c);
        c.a = 0;
        c.b = bi;
        struct Corner {
          f3 p;
          float then;
        } p[8];
        int k = 0;
        for (int m = 0; m < 8; m++) {
          f3 e = w.x * (m & 1 ? w.h.x : -w.h.x) + w.y * (m & 2 ? w.h.y : -w.h.y) + w.z * (m & 4 ? w.h.z : -w.h.z);
          p[m] = {w.c + e, w.c.y + e.y + std::min(0.f, vb.y + simd_cross(wb, arm + e).y) * dt};
        }
        std::sort(p, p + 8, [](const Corner& a, const Corner& b) { return a.then < b.then; });
        while (k < 4 && p[k].then < MARGIN) k++;
        if (!k) k = 4;
        f3 mid = v3(0, 0, 0);
        for (int m = 0; m < k; m++) mid += p[m].p / (float)k;
        c.n = v3(0, 1, 0);
        c.u = v3(1, 0, 0);
        c.v = simd_cross(c.n, c.u);
        c.count = k;
        float ext = 0;
        for (int m = 0; m < k; m++) {
          f3 d = p[m].p - mid;
          c.du[m] = simd_dot(d, c.u);
          c.dv[m] = simd_dot(d, c.v);
          c.s[m] = p[m].p.y;
          ext = std::max(ext, simd_length(d));
        }
        c.spin = .5f * ext + .01f;
        c.rA = c.rB = mid;
        c.mu = .65f;
        c.joint = 0x40000000u | i;
        out.push_back(c);
      }
      for (int a = r[0]; a <= r[1]; a++)
        for (int b = r[2]; b <= r[3]; b++)
          for (int g = r[4]; g <= r[5]; g++) {
            size_t k = ((size_t)a * gy + b) * gz + g;
            for (uint32_t m = cellStart[k]; m < cellStart[k + 1]; m++) {
              uint32_t j = cellItem[m];
              bool wall = j >= nb;
              uint32_t bj = wall ? 0 : B.box[j].body;
              if (!wall && (bj == bi || (isLoose[bj] && !B.body[bj].fixed && j < i))) continue;
              if (simd_any(lo[j] > hi[i]) || simd_any(hi[j] < lo[i])) continue;
              if (std::find(seen.begin(), seen.end(), j) != seen.end()) continue;
              seen.push_back(j);
              if (!wall) {
                auto& P = PA[bi];
                if (std::find(P.begin(), P.end(), bj) != P.end()) continue;
              }
              // neighbours from the start that have hardly moved
              const Box& o = wall ? fixedBox[j - nb] : W[j];
              f3 d0 = (wall ? o.c : B.box[j].c) - B.box[i].c, d1 = o.c - w.c;
              if (simd_length_squared(d1 - simd_act(q[bi], d0)) < .0016f) continue;
              Con c;
              memset((void*)&c, 0, sizeof c);
              uint32_t lowB = std::min(bi, bj);
              bool swap = bi != lowB;
              if (!hit(swap ? o : w, swap ? w : o, c)) continue;
              c.a = swap ? bj : bi;
              c.b = swap ? bi : bj;
              c.mu = .6f;
              c.joint = 0x80000000u | (hash32(std::min(i, j) * 2654435761u ^ hash32(std::max(i, j))) >> 1);
              out.push_back(c);
            }
          }
    }
  });
  // ground and walls first: they get the first colour, which the last sweep solves last, and what is solved last holds
  // best
  for (int others = 0; others < 2; others++)
    for (auto& f : found)
      for (Con& c : f)
        if ((c.a > 0) == others) touch.push_back(c);
  touching = (int)touch.size();
  // Forces of the step before are the first guess
  static thread_local std::unordered_map<uint32_t, uint32_t> last;
  last.clear();
  last.reserve(old.size() * 2);
  for (uint32_t i = 0; i < old.size(); i++) last[old[i].joint] = i;
  for (Con& c : touch) {
    f3 mid = c.rA;
    f3 pa = c.a ? x[c.a] : v3(0, 0, 0), pb = x[c.b];
    auto l = last.find(c.joint);
    c.fresh = l == last.end() || old[l->second].force() <= 0;
    if (!c.fresh) {
      const Con& o = old[l->second];
      if (simd_dot(o.n, c.n) > .9f) {
        bool taken[4] = {};
        f3 om = pb + (o.rB);
        (void)om;
        for (int k = 0; k < c.count; k++) {
          int bk = -1;
          float bd = .01f;
          for (int m = 0; m < o.count; m++)
            if (!taken[m]) {
              f3 w = o.rB + o.u * o.du[m] + o.v * o.dv[m] - (mid - pb + c.u * c.du[k] + c.v * c.dv[k]);
              float l2 = simd_length_squared(w);
              if (l2 < bd) {
                bd = l2;
                bk = m;
              }
            }
          if (bk >= 0) {
            c.f[k] = o.f[bk];
            taken[bk] = true;
          }
        }
        f3 T = o.u * o.tu + o.v * o.tv;
        c.tu = simd_dot(T, c.u);
        c.tv = simd_dot(T, c.v);
        c.tw = o.tw;
      }
    }
    c.rA = mid - pa;
    c.rB = mid - pb;
  }
}

void Collapse::colour() {  // no two contacts of one colour share a stone, so that a colour can be solved in parallel
  const int MAXC = 30;
  colours.assign(MAXC + 1, {});
  std::vector<uint64_t> used(B.body.size(), 0);
  for (Con& c : touch) {
    bool da = mass[c.a].im > 0, db = mass[c.b].im > 0;
    if (!da && !db) continue;
    uint64_t u = (da ? used[c.a] : 0) | (db ? used[c.b] : 0);
    int k = u == ~0ull ? 64 : __builtin_ctzll(~u);
    if (k >= MAXC) k = MAXC;
    else {
      if (da) used[c.a] |= 1ull << k;
      if (db) used[c.b] |= 1ull << k;
    }
    colours[k].push_back(&c);
  }
}

// One picture. Contacts are found again for each part of it: a fast stone moves by up to 19 cm in a part
void Collapse::step(float dt, int sub) {
  time += dt;
  impacts.clear();
  if (quiet) {
    fastest = motion = 0;
    return;
  }
  pool->wake();
  bool still = true;
  for (int i = 0; i < sub; i++) still &= part(dt / sub);
  pool->rest();
  quiet = still;
  open = 0;
  for (uint8_t s : state) open += s == 2;
}
bool Collapse::part(float h) {
  double t0 = now();
  const int nb = (int)B.body.size();
  contacts(h);
  X0 = X;
  Q0 = Q;
  back = !back;
  pool->run(nb, 256, [&](int s, int e) {
    for (int i = std::max(1, s); i < e; i++) {
      dx[i] = dr[i] = v3(0, 0, 0);
      if (mass[i].im <= 0) continue;
      simd_float3x3 R = simd_matrix3x3(q[i]);
      mass[i].I = simd_mul(R, simd_mul(Iinv0[i], simd_transpose(R)));
      vel[i] = {simd_float(V[i].v), simd_float(V[i].w)};
    }
  });
  vel[0] = {v3(0, 0, 0), v3(0, 0, 0)};
  Con* TO = touch.data();
  pool->run((int)touch.size(), 128, [&](int s, int e) {
    for (int j = s; j < e; j++) {
      Con& c = TO[j];
      prepare(c);
      c.speed =
          c.fresh
              ? -simd_dot(vel[c.b].v + simd_cross(vel[c.b].w, c.rB) - vel[c.a].v - simd_cross(vel[c.a].w, c.rA), c.n)
              : 0;
    }
  });
  colour();
  double t1 = now();
  tHit += t1 - t0;
  Vel* VE = vel.data();
  f3 *DX = dx.data(), *DR = dr.data();
  std::vector<std::vector<Con*>*> list;
  for (auto& L : colours)
    if (!L.empty()) list.push_back(&L);
  const int nc = (int)list.size();
  const std::vector<Con*>* over = colours.empty() ? nullptr : &colours.back();
  auto sweep = [&](auto&& f, bool back = false, int skip = 0) {
    for (int n = skip; n < nc; n++) {
      auto& L = *list[back ? nc - 1 - n : n];
      Con* const* P = L.data();
      if (&L == over) {
        if (back)
          for (size_t i = L.size(); i-- > 0;) f(*P[i]);
        else
          for (Con* c : L) f(*c);
        continue;
      }
      pool->run((int)L.size(), 48, [&](int s, int e) {
        for (int i = s; i < e; i++) f(*P[i]);
      });
    }
  };
  for (int i = 1; i < nb; i++)
    if (mass[i].im > 0) {
      V[i].v *= 1 - .01 * h;
      V[i].w *= 1 - .05 * h;
      V[i].v.y -= GR * h;
    }
  if (nc) {
    pool->run(nb, 512, [&](int s, int e) {
      for (int i = std::max(1, s); i < e; i++) VE[i] = {simd_float(V[i].v), simd_float(V[i].w)};
    });
    sweep([&](Con& c) { warm(c); });
    for (int n = 0; n < 4; n++) sweep([&](Con& c) { solve(c, h); }, n & 1, n > 0);
    // stones that rock on each other lose energy where they touch
    std::vector<uint8_t> in(nb);
    for (const Con& c : touch) in[c.a] = in[c.b] = 1;
    for (int i = 1; i < nb; i++)
      if (in[i] && mass[i].im > 0) {
        float sp = simd_length(VE[i].v) + .3f * simd_length(VE[i].w), k = sp < .1f ? 1 - 1.2f * h : 1;
        V[i] = {simd_double(VE[i].v * k), simd_double(VE[i].w * k)};
      }
  }
  double t2 = now();
  springs(h);
  double t3 = now();
  Spring* bed = S->bed.data();
  const double* Y = S->y.data();
  pool->run(S->n, 128, [&](int s, int e) {
    for (int c = s; c < e; c++) {
      uint32_t i = S->stone[c];
      if (!gone[i])
        V[i] = {d3{Y[6 * c], Y[6 * c + 1], Y[6 * c + 2]} / h, d3{Y[6 * c + 3], Y[6 * c + 4], Y[6 * c + 5]} / h};
    }
  });
  // The floor has the last word, for speeds and for places: beds that hold a group together press its lowest stone down
  // with the weight of the whole group. Not so the other contacts: a push that the beds do not know of would add energy
  std::vector<Con*> floor;
  for (Con& c : touch)
    if (c.floor()) floor.push_back(&c);
  for (Con* c : floor) VE[c->b] = {simd_float(V[c->b].v), simd_float(V[c->b].w)};
  for (int n = 0; n < 2; n++)
    for (Con* c : floor) solve(*c, h);
  for (Con* c : floor) V[c->b] = {simd_double(VE[c->b].v), simd_double(VE[c->b].w)};
  pool->run(nb, 256, [&](int s, int e) {
    for (int i = std::max(1, s); i < e; i++)
      if (mass[i].im > 0) {
        DX[i] = simd_float(V[i].v * h);
        DR[i] = simd_float(V[i].w * h);
      }
  });
  if (nc) sweep([&](Con& c) { settle(c, BETA); }, back);
  for (int n = 0; n < 2; n++)
    for (Con* c : floor) settle(*c, 1, .1f);
  for (const Con& c : touch)
    if (c.speed > .8f && c.force() > 0) {
      float m = 1 / std::max(1e-6f, c.K[0]);
      f3 p = (c.a ? x[c.a] : v3(0, 0, 0)) + c.rA;
      if (c.floor()) p.y = 0;
      impacts.push_back({p, .5f * m * c.speed * c.speed, m});
    }
  tTouch += now() - t3 + t2 - t1;
  pool->run(nb, 256, [&](int s, int e) {
    for (int i = std::max(1, s); i < e; i++)
      if (mass[i].im > 0) {
        X[i] = X0[i] + simd_double(DX[i]);
        d3 r = simd_double(DR[i]);
        double an = simd_length(r);
        Q[i] = an > 1e-12 ? simd_normalize(simd_mul(simd_quaternion(an, r / an), Q0[i])) : Q0[i];
      }
  });
  // Mortar that was pulled or pushed aside more than it can hold is cracked for good
  std::atomic<int> cr{0};
  pool->run((int)S->bed.size(), 512, [&](int s0, int e0) {
    for (int j = s0; j < e0; j++) {
      if (state[j] == 2) continue;
      Spring& s = bed[j];
      double lo = 0, N = 0;
      for (int k = 0; k < 4; k++) {
        lo = std::min(lo, s.z[k]);
        N += s.z[k];
      }
      double cap = s.mu * std::max(0., N) + s.shear, T = sqrt(s.z[4] * s.z[4] + s.z[5] * s.z[5]);
      bool slide = T > .9999 * cap || fabs(s.z[6]) > .9999 * cap * s.spin;
      if (slide) s.slid = true;
      if (state[j] == 0 && s.mu > 0 && ((s.hold > 0 && lo <= -.9999 * s.hold) || slide)) {
        state[j] = 1;
        s.hold = s.shear = 0;
        cr++;
      }
    }
  });
  fastest = 0;
  double all = 0;
  float shift = 0;
  for (int i = 1; i < nb; i++) {
    if (mass[i].im <= 0) continue;
    double l = simd_length(V[i].v), w = simd_length(V[i].w);
    if (l > LIMIT) V[i].v *= LIMIT / l;
    if (w > 25) V[i].w *= 25 / w;
    x[i] = simd_float(X[i]);
    q[i] = simd_quaternion((float)Q[i].vector.x, (float)Q[i].vector.y, (float)Q[i].vector.z, (float)Q[i].vector.w);
    if (x[i].y < -5) {
      gone[i] = 1;
      mass[i].im = 0;
    }
    fastest = std::max(fastest, (float)(l + w * .3));
    shift = std::max(shift, simd_length_squared(dx[i]) + simd_length_squared(dr[i]));
    all += .5 * B.body[i].mass * l * l;
  }
  motion = (float)(all / 1e6);
  cracked += cr;
  return fastest < 1e-5f && shift < 1e-14f && !cr;
}
