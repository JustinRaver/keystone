#include "kit.h"
#include <cassert>

uint32_t hash32(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return x;
}

uint32_t octEncode(f3 n) {
  float s = fabsf(n.x) + fabsf(n.y) + fabsf(n.z);
  if (s < 1e-9f) {
    n = v3(0, 1, 0);
    s = 1;
  }
  n /= s;
  float u = n.x, v = n.y;
  if (n.z < 0) {
    float a = (1 - fabsf(v)) * (u >= 0 ? 1 : -1), b = (1 - fabsf(u)) * (v >= 0 ? 1 : -1);
    u = a;
    v = b;
  }
  int iu = (int)lroundf(clampf(u, -1, 1) * 32767), iv = (int)lroundf(clampf(v, -1, 1) * 32767);
  return (uint32_t)(uint16_t)(int16_t)iu | ((uint32_t)(uint16_t)(int16_t)iv << 16);
}
f3 octDecode(uint32_t e) {
  float u = (int16_t)(e & 0xffff) / 32767.0f, v = (int16_t)(e >> 16) / 32767.0f;
  f3 n = v3(u, v, 1 - fabsf(u) - fabsf(v));
  float t = std::max(-n.z, 0.0f);
  n.x += n.x >= 0 ? -t : t;
  n.y += n.y >= 0 ? -t : t;
  return norm(n);
}

// ---------------------------------------------------------------- outlines
static float cross2(f2 a, f2 b) { return a.x * b.y - a.y * b.x; }
static std::vector<int> triangulate(const std::vector<f2>& p) {
  std::vector<int> id(p.size()), out;
  for (size_t i = 0; i < p.size(); i++) id[i] = (int)i;
  int guard = 0;
  while (id.size() > 3 && guard++ < 4000) {
    bool cut = false;
    for (size_t i = 0; i < id.size(); i++) {
      int a = id[(i + id.size() - 1) % id.size()], b = id[i], c = id[(i + 1) % id.size()];
      if (cross2(p[b] - p[a], p[c] - p[b]) <= 1e-10f) continue;
      bool in = false;
      for (int k : id) {
        if (k == a || k == b || k == c) continue;
        if (cross2(p[b] - p[a], p[k] - p[a]) > -1e-9f && cross2(p[c] - p[b], p[k] - p[b]) > -1e-9f &&
            cross2(p[a] - p[c], p[k] - p[c]) > -1e-9f) {
          in = true;
          break;
        }
      }
      if (in) continue;
      out.insert(out.end(), {a, b, c});
      id.erase(id.begin() + i);
      cut = true;
      break;
    }
    if (!cut) { id.erase(id.begin()); }
  }
  if (id.size() == 3) out.insert(out.end(), {id[0], id[1], id[2]});
  return out;
}
Profile makeProfile(std::vector<f2> q, float crease) {
  std::vector<f2> p;
  for (f2 a : q)
    if (p.empty() || simd_distance(a, p.back()) > 1e-5f) p.push_back(a);
  if (simd_distance(p.front(), p.back()) < 1e-5f) p.pop_back();
  float area = 0;
  int n = (int)p.size();
  for (int i = 0; i < n; i++) area += cross2(p[i], p[(i + 1) % n]);
  if (area < 0) std::reverse(p.begin(), p.end());
  Profile P;
  P.p = p;
  P.na.resize(n);
  P.nb.resize(n);
  P.nv.resize(n);
  std::vector<f2> sn(n);
  for (int i = 0; i < n; i++) {
    f2 d = norm(p[(i + 1) % n] - p[i]);
    sn[i] = v2(d.y, -d.x);
  }
  float cc = cosf(crease * PI / 180);
  for (int i = 0; i < n; i++) {
    int j = (i + n - 1) % n;  // segment that ends at point i
    f2 m = norm(sn[i] + sn[j]);
    P.nv[i] = m / std::max(0.35f, simd_dot(m, sn[i]));
    bool soft = simd_dot(sn[i], sn[j]) > cc;
    P.na[i] = soft ? m : sn[i];
    P.nb[j] = soft ? m : sn[j];
  }
  P.cap = triangulate(p);
  return P;
}
std::vector<f2> arcPts(f2 c, float r, float a0, float a1, int n) {
  std::vector<f2> o;
  for (int i = 0; i <= n; i++) {
    float a = mix(a0, a1, i / (float)n) * PI / 180;
    o.push_back(c + v2(cosf(a), sinf(a)) * r);
  }
  return o;
}
Profile circleProfile(int seg, float r) {
  std::vector<f2> p;
  for (int i = 0; i < seg; i++) {
    float a = 2 * PI * i / seg;
    p.push_back(v2(cosf(a), sinf(a)) * r);
  }
  return makeProfile(p, 50);
}
Profile polyProfile(int s, float r, float ph) {
  std::vector<f2> p;
  for (int i = 0; i < s; i++) {
    float a = 2 * PI * i / s + ph;
    p.push_back(v2(cosf(a), sinf(a)) * r);
  }
  return makeProfile(p, 5);
}
Profile rectProfile(float w, float h) {
  return makeProfile({v2(-w / 2, -h / 2), v2(w / 2, -h / 2), v2(w / 2, h / 2), v2(-w / 2, h / 2)}, 5);
}
Profile mirrored(std::vector<f2> h, float crease) {
  std::vector<f2> p = h;
  for (int i = (int)h.size() - 1; i >= 0; i--)
    if (h[i].x > 1e-5f) p.push_back(v2(-h[i].x, h[i].y));
  return makeProfile(p, crease);
}
Profile radialProfile(int seg, const std::function<float(float)>& r, float crease) {
  std::vector<f2> p;
  for (int i = 0; i < seg; i++) {
    float a = 2 * PI * i / seg;
    p.push_back(v2(cosf(a), sinf(a)) * r(a));
  }
  return makeProfile(p, crease);
}

Profile unionProfile(int seg, std::vector<Disc> d, float crease) {
  auto best = [d](float a, float off, int& who) {
    f2 e = v2(cosf(a), sinf(a));
    float m = 0.02f;
    who = -1;
    for (size_t i = 0; i < d.size(); i++) {
      const Disc& q = d[i];
      float k = simd_dot(q.c, e), rr = q.r + off, D = rr * rr - simd_dot(q.c, q.c) + k * k;
      if (D > 0 && rr > 0 && k + sqrtf(D) > m) {
        m = k + sqrtf(D);
        who = (int)i;
      }
    }
    return m;
  };
  std::vector<float> ang;
  for (int i = 0; i < seg; i++) {
    float a0 = 2 * PI * i / seg, a1 = 2 * PI * (i + 1) / seg;
    int w0, w1;
    best(a0, 0, w0);
    best(a1, 0, w1);
    ang.push_back(a0);
    if (w0 != w1) {
      float lo = a0, hi = a1;
      for (int k = 0; k < 24; k++) {
        float m = (lo + hi) / 2;
        int w;
        best(m, 0, w);
        if (w == w0) lo = m;
        else hi = m;
      }
      ang.push_back((lo + hi) / 2);
    }
  }
  std::vector<f2> p;
  std::vector<float> keep;
  for (size_t i = 0; i < ang.size(); i++) {
    if (i && ang[i] - ang[i - 1] < 0.35f * 2 * PI / seg) {
      int w0, w1;
      best(ang[i] - 1e-3f, 0, w0);
      best(ang[i] + 1e-3f, 0, w1);
      if (w0 == w1) continue;
      if (!keep.empty()) {
        keep.pop_back();
        p.pop_back();
      }
    }
    int w;
    float r = best(ang[i], 0, w);
    keep.push_back(ang[i]);
    p.push_back(v2(cosf(ang[i]), sinf(ang[i])) * r);
  }
  Profile P = makeProfile(p, crease);
  P.radial = [best](float a, float off) {
    int w;
    return best(a, off, w);
  };
  return P;
}

// ---------------------------------------------------------------- pointed arch
Arc2::Arc2(float hs, float y, float rise) : s(hs), y0(y), h(rise) {
  cx = (h * h - s * s) / (2 * s);
  R = cx + s;
  a1 = atan2f(h, cx);
}
f2 Arc2::at(float t, float off) const {
  float a = (off ? acosf(clampf(cx / (R + off), -1, 1)) : a1) * t;
  return v2((R + off) * cosf(a) - cx, y0 + (R + off) * sinf(a));
}
f2 Arc2::tan(float t) const {
  float a = a1 * t;
  return v2(-sinf(a), cosf(a));
}
float Arc2::halfWidthAt(float y, float off) const {
  if (y <= y0) return s + off;
  float r = R + off, d = y - y0;
  if (d >= r) return 0;
  return std::max(0.0f, sqrtf(r * r - d * d) - cx);
}

// ---------------------------------------------------------------- builder
void Builder::begin() {
  Stone s{};
  s.i0 = (uint32_t)idx.size();
  s.v0 = (uint32_t)pos.size();
  s.mat = mat;
  s.kind = kind;
  s.zone = zone;
  stones.push_back(s);
  seed = hash32(seed + 77);
}
void Builder::end() {
  Stone& s = stones.back();
  s.in = (uint32_t)idx.size() - s.i0;
  s.vn = (uint32_t)pos.size() - s.v0;
  if (!s.in) {
    stones.pop_back();
    return;
  }
  s.lo = v3(1e9, 1e9, 1e9);
  s.hi = -s.lo;
  for (uint32_t i = s.v0; i < s.v0 + s.vn; i++) {
    f3 p = v3(pos[i].x, pos[i].y, pos[i].z);
    s.lo = simd_min(s.lo, p);
    s.hi = simd_max(s.hi, p);
  }
  float y = s.mid().y;
  // 0: it was there before the work
  {
    float late = rnd() * tJitter;
    s.t =
        tFixed == 0 ? 0 : (tFixed > 0 ? tFixed : mix(tA, tB, clampf((y - yA) / std::max(1e-3f, yB - yA), 0, 1))) + late;
  }
  s.t2 = tEnd < 8 ? tEnd + rnd() * tJitter : 9;
  uint32_t h = hash32((uint32_t)stones.size() * 2654435761u + zone * 7919u + seed) & 0xffffff;
  if (tint >= 0) h = (h & 0xffff) | (uint32_t)tint << 16;
  // the grain runs along the piece
  if (s.mat == M_WOOD || s.mat == M_OAK || s.mat == M_SCAFFOLD) {
    f3 d = s.hi - s.lo;
    uint32_t axis = d.x > d.y && d.x > d.z ? 0 : d.y > d.z ? 1 : 2;
    h = (h & 0x3fffff) | axis << 22;
  }
  for (uint32_t i = s.i0 / 3; i < (s.i0 + s.in) / 3; i++) prim[i].meta = (prim[i].meta & 255) | (h << 8);
}
uint32_t Builder::vert(f3 l) {
  f3 p = xf.pt(l);
  pos.push_back({p.x, p.y, p.z});
  return (uint32_t)pos.size() - 1;
}
void Builder::tri(uint32_t a, uint32_t b, uint32_t c, f3 na, f3 nb, f3 nc) {
  idx.insert(idx.end(), {a, b, c});
  prim.push_back({{octEncode(norm(xf.dir(na))), octEncode(norm(xf.dir(nb))), octEncode(norm(xf.dir(nc)))}, mat});
}

void Builder::hexa(const f3 c[8], float bevel) {
  begin();
  f3 mid = v3(0, 0, 0);
  for (int i = 0; i < 8; i++) mid += c[i] / 8;
  f3 fn[3][2];
  uint32_t V[8][3];
  for (int f = 0; f < 3; f++)
    for (int s = 0; s < 2; s++) {
      int g = 1 << ((f + 1) % 3), h = 1 << ((f + 2) % 3), b = s << f;
      f3 n = simd_cross(c[b | g | h] - c[b], c[b | h] - c[b | g]);
      f3 fc = (c[b] + c[b | g] + c[b | h] + c[b | g | h]) / 4;
      n = norm(n);
      if (simd_dot(n, fc - mid) < 0) n = -n;
      fn[f][s] = n;
    }
  for (int k = 0; k < 8; k++) {
    f3 d[3];
    for (int a = 0; a < 3; a++) {
      f3 e = c[k ^ (1 << a)] - c[k];
      float l = simd_length(e);
      d[a] = l > 1e-5f ? e / l * std::min(bevel, l * 0.3f) : v3(0, 0, 0);
    }
    for (int f = 0; f < 3; f++) V[k][f] = vert(c[k] + d[(f + 1) % 3] + d[(f + 2) % 3]);
  }
  for (int f = 0; f < 3; f++)
    for (int s = 0; s < 2; s++) {
      int g = 1 << ((f + 1) % 3), h = 1 << ((f + 2) % 3), b = s << f;
      f3 n = fn[f][s];
      uint32_t A = V[b][f], B = V[b | g][f], C = V[b | g | h][f], D = V[b | h][f];
      tri(A, B, C, n, n, n);
      tri(A, C, D, n, n, n);
    }
  if (bevel > 0) {
    for (int e = 0; e < 3; e++)
      for (int sg = 0; sg < 2; sg++)
        for (int sh = 0; sh < 2; sh++) {
          int g = (e + 1) % 3, h = (e + 2) % 3, k0 = (sg << g) | (sh << h), k1 = k0 | (1 << e);
          f3 ng = fn[g][sg], nh = fn[h][sh];
          uint32_t A = V[k0][g], B = V[k1][g], C = V[k1][h], D = V[k0][h];
          tri(A, B, C, ng, ng, nh);
          tri(A, C, D, ng, nh, nh);
        }
    for (int k = 0; k < 8; k++) tri(V[k][0], V[k][1], V[k][2], fn[0][k & 1], fn[1][(k >> 1) & 1], fn[2][(k >> 2) & 1]);
  }
  end();
}
void Builder::box(f3 lo, f3 hi, float bevel) {
  f3 c[8];
  for (int k = 0; k < 8; k++) c[k] = v3(k & 1 ? hi.x : lo.x, k & 2 ? hi.y : lo.y, k & 4 ? hi.z : lo.z);
  hexa(c, bevel);
}

// Skin between outlines. The caller opens and closes the stone.
void Builder::loft(const Profile& P, const std::vector<Ring>& R, bool cap0, bool cap1) {
  int n = P.n(), m = (int)R.size();
  uint32_t base = (uint32_t)pos.size();
  std::vector<f3> L(n * m);
  std::vector<std::vector<f2>> NA(m), NB(m);  // an offset outline has its own edges
  std::vector<f2> Q(n);
  for (int i = 0; i < m; i++) {
    for (int j = 0; j < n; j++) {
      f2 q = P.p[j];
      if (R[i].off != 0) {
        if (P.radial) {
          float a = atan2f(q.y, q.x);
          q = v2(cosf(a), sinf(a)) * P.radial(a, R[i].off);
        } else q += P.nv[j] * R[i].off;
      }
      Q[j] = q;
      q *= R[i].scale;
      L[i * n + j] = R[i].f.o + R[i].f.a * q.x + R[i].f.b * q.y;
      vert(L[i * n + j]);
    }
    if (R[i].off != 0 && P.radial) {
      NA[i].resize(n);
      NB[i].resize(n);
      std::vector<f2> sn(n);
      for (int j = 0; j < n; j++) {
        f2 d = Q[(j + 1) % n] - Q[j];
        sn[j] = simd_length(d) > 1e-6f ? norm(v2(d.y, -d.x)) : P.na[j];
      }
      for (int j = 0; j < n; j++) {
        int k = (j + n - 1) % n;
        bool soft = simd_dot(sn[j], sn[k]) > .80f;
        f2 a = norm(sn[j] + sn[k]);
        NA[i][j] = soft ? a : sn[j];
        NB[i][k] = soft ? a : sn[k];
      }
    }
  }
  auto bandN = [&](int band, int j, f2 pn, int ring) {  // normal of a band at a point, tilted by the slope of the band
    f3 d = L[(band + 1) * n + j] - L[band * n + j];
    const Frame& f = R[ring].f;
    f3 mdir = f.a * pn.x + f.b * pn.y;
    f3 N = mdir * simd_dot(d, f.t) - f.t * simd_dot(d, mdir);
    return simd_length(N) > 1e-9f ? norm(N) : mdir;
  };
  for (int i = 0; i + 1 < m; i++)
    for (int j = 0; j < n; j++) {
      int k = (j + 1) % n;
      f3 N[4];
      for (int c = 0; c < 4; c++) {
        int up = c >> 1, e = c & 1, ring = i + up, pt = e ? k : j;
        f2 pn = NA[ring].empty() ? (e ? P.nb[j] : P.na[j]) : (e ? NB[ring][j] : NA[ring][j]);
        f3 a = bandN(i, pt, pn, ring);
        int other = up ? i + 1 : i - 1;
        if (other >= 0 && other + 1 < m) {
          f3 b = bandN(other, pt, pn, ring);
          if (simd_dot(a, b) > 0.80f) a = norm(a + b);
        }
        N[c] = a;
      }
      uint32_t A = base + i * n + j, B = base + i * n + k, C = base + (i + 1) * n + j, D = base + (i + 1) * n + k;
      tri(A, B, D, N[0], N[1], N[3]);
      tri(A, D, C, N[0], N[3], N[2]);
    }
  for (int e = 0; e < 2; e++) {
    if (!(e ? cap1 : cap0)) continue;
    int r = e ? m - 1 : 0;
    if (R[r].scale < 1e-4f) continue;
    f3 t = R[r].f.t * (e ? 1.0f : -1.0f);
    for (size_t c = 0; c + 2 < P.cap.size(); c += 3)
      tri(base + r * n + P.cap[c], base + r * n + P.cap[c + 1], base + r * n + P.cap[c + 2], t, t, t);
  }
}
// One stone with a small groove at both joints.
void Builder::loftStone(const Profile& P, std::vector<Ring> R, float b, bool c0, bool c1) {
  begin();
  if (b > 0) {
    Ring s = R.front(), e = R.back();
    float l0 = simd_distance(R[1].f.o, s.f.o), l1 = simd_distance(R[R.size() - 2].f.o, e.f.o);
    R.front().f.o += s.f.t * std::min(b, l0 * 0.3f);
    R.back().f.o -= e.f.t * std::min(b, l1 * 0.3f);
    s.off -= b;
    e.off -= b;
    R.insert(R.begin(), s);
    R.push_back(e);
  }
  loft(P, R, c0, c1);
  end();
}
void Builder::tube(const std::vector<f3>& path, const std::vector<f2>& rad, int sides, f3 side, bool closed) {
  Profile C = circleProfile(sides);
  uint32_t base = (uint32_t)pos.size();
  int m = (int)path.size();
  std::vector<f3> L(m * sides), N(m * sides, v3(0, 0, 0));
  f3 s = side;
  for (int i = 0; i < m; i++) {
    f3 t = norm(path[std::min(i + 1, m - 1)] - path[std::max(i - 1, 0)]);
    s = norm(s - t * simd_dot(s, t));
    f3 u = simd_cross(t, s);
    for (int j = 0; j < sides; j++) L[i * sides + j] = path[i] + s * (C.p[j].x * rad[i].x) + u * (C.p[j].y * rad[i].y);
  }
  for (int i = 0; i + 1 < m; i++)
    for (int j = 0; j < sides; j++) {
      int k = (j + 1) % sides;
      f3 a = L[i * sides + j], b = L[i * sides + k], c = L[(i + 1) * sides + j], d = L[(i + 1) * sides + k];
      f3 fn = simd_cross(d - a, c - b);
      if (simd_dot(fn, (a + b + c + d) / 4 - (path[i] + path[i + 1]) / 2) < 0) fn = -fn;
      N[i * sides + j] += fn;
      N[i * sides + k] += fn;
      N[(i + 1) * sides + j] += fn;
      N[(i + 1) * sides + k] += fn;
    }
  for (f3 p : L) vert(p);
  for (f3& q : N) q = norm(q);
  for (int i = 0; i + 1 < m; i++)
    for (int j = 0; j < sides; j++) {
      int k = (j + 1) % sides, A = i * sides + j, B = i * sides + k, D = (i + 1) * sides + j, E = (i + 1) * sides + k;
      tri(base + A, base + B, base + E, N[A], N[B], N[E]);
      tri(base + A, base + E, base + D, N[A], N[E], N[D]);
    }
  if (closed)
    for (int e = 0; e < 2; e++) {
      int r = e ? m - 1 : 0;
      f3 t = norm(path[e ? m - 1 : 0] - path[e ? m - 2 : 1]);
      uint32_t c = vert(path[r]);
      for (int j = 0; j < sides; j++) tri(c, base + r * sides + j, base + r * sides + (j + 1) % sides, t, t, t);
    }
}
void Builder::mesh(const Mesh& m, const Xf& at) {
  push(at);
  uint32_t base = (uint32_t)pos.size();
  for (f3 p : m.p) vert(p);
  for (size_t i = 0; i + 2 < m.i.size(); i += 3)
    tri(base + m.i[i], base + m.i[i + 1], base + m.i[i + 2], m.n[m.i[i]], m.n[m.i[i + 1]], m.n[m.i[i + 2]]);
  pop();
}

// ---------------------------------------------------------------- elements
static Frame upFrame(f3 o) { return {o, v3(1, 0, 0), v3(0, 0, -1), v3(0, 1, 0)}; }
void Builder::lathe(f3 c, const std::vector<f2>& ry, int seg, bool polygon, float phase) {
  static thread_local std::map<int, Profile> cache;
  int key = seg * 4 + (polygon ? 1 : 0) + (int)(phase * 1000) * 1024;
  auto it = cache.find(key);
  if (it == cache.end()) it = cache.emplace(key, polygon ? polyProfile(seg, 1, phase) : circleProfile(seg)).first;
  std::vector<Ring> R;
  for (f2 q : ry) R.push_back({upFrame(c + v3(0, q.y, 0)), 0, std::max(q.x, 1e-4f)});
  begin();
  loft(it->second, R);
  end();
}
void Builder::shaft(f3 b, float r, float y1, float drum, int seg) {
  int n = std::max(1, (int)lroundf((y1 - b.y) / drum));
  for (int i = 0; i < n; i++) {
    float a = mix(b.y, y1, i / (float)n), c = mix(b.y, y1, (i + 1) / (float)n), e = 0.006f;
    lathe(v3(b.x, 0, b.z), {v2(r - e, a), v2(r, a + e), v2(r, c - e), v2(r - e, c)}, seg);
  }
}
void Builder::ribArc(const Profile& P, const std::function<Frame(float)>& at, float len, float stoneLen, int seg,
                     float bevel) {
  int n = std::max(1, (int)lroundf(len / stoneLen));
  for (int i = 0; i < n; i++) {
    std::vector<Ring> R;
    for (int k = 0; k <= seg; k++) R.push_back({at((i + k / (float)seg) / n)});
    loftStone(P, R, bevel);
  }
}
// Both halves of an arch and its keystone. Profile: x across the wall, y outwards from the curve.
void Builder::archRing(const Profile& P, const Arc2& A, f3 c, f3 along, f3 up, float stoneLen, float off, float w) {
  f3 across = simd_cross(along, up);
  int n = std::max(3, (int)lroundf(A.len() / stoneLen));
  float key = 0.5f / n;
  for (int side = -1; side <= 1; side += 2) {
    auto fr = [&](float t) {
      f2 p = A.at(t, off), d = A.tan(t);
      Frame f;
      f.o = c + along * (p.x * side) + up * p.y + across * w;
      f.a = across;
      // both halves meet on a plumb joint
      if (t > .9995f) {
        f.t = along * (float)-side;
        f.b = up * A.apex(off);
        return f;
      }
      f.t = norm(along * (d.x * side) + up * d.y);
      f.b = norm(along * (d.y * side) - up * d.x);
      return f;
    };
    for (int i = 0; i < n; i++) {
      std::vector<Ring> R;
      float t0 = i / (float)n * (1 - key), t1 = (i + 1) / (float)n * (1 - key);
      int seg = std::max(2, (int)ceilf(A.len() * (t1 - t0) / 0.28f));
      for (int k = 0; k <= seg; k++) R.push_back({fr(mix(t0, t1, k / (float)seg))});
      loftStone(P, R);
    }
    if (side > 0) {  // the keystone closes the ring; laid last because it is the highest
      std::vector<Ring> R;
      auto fl = [&](float t) {
        f2 p = A.at(t, off), d = A.tan(t);
        Frame f;
        f.o = c - along * p.x + up * p.y + across * w;
        f.t = norm(-along * d.x + up * d.y);
        f.b = norm(-along * d.y - up * d.x);
        f.a = across;
        if (t > .9995f) {
          f.t = along;
          f.b = up * A.apex(off);
        }
        return f;
      };
      begin();
      R = {{fr(1 - key)}, {fr(1 - key * 0.5f)}, {fr(1)}};
      loft(P, R, true, true);
      R = {{fl(1 - key)}, {fl(1 - key * 0.5f)}, {fl(1)}};
      loft(P, R, true, true);
      end();
    }
  }
}
void Builder::lineRun(const Profile& P, f3 a, f3 b, f3 side, f3 up, float stoneLen, float bevel) {
  float len = simd_distance(a, b);
  f3 t = norm(b - a);
  int n = std::max(1, (int)lroundf(len / stoneLen));
  for (int i = 0; i < n; i++) {
    std::vector<Ring> R;
    R.push_back({{mix(a, b, i / (float)n), side, up, t}});
    R.push_back({{mix(a, b, (i + 1) / (float)n), side, up, t}});
    loftStone(P, R, bevel);
  }
}
// Coursed wall in the local plane: x along the wall, y up, z through the wall (w0 is the inside face).
void Builder::ashlar(float v0, float v1, float w0, float w1, const std::function<void(float, Spans&)>& solid, float ch,
                     float bl, int layers, uint8_t mi, uint8_t mo) {
  uint8_t keep = mat;
  int nc = std::max(1, (int)lroundf((v1 - v0) / ch));
  auto lay = [&](int c, float ya, float yb, const Spans& A, const Spans& B) {
    for (size_t s = 0; s < A.size(); s++) {
      float la = A[s].y - A[s].x, lb = B[s].y - B[s].x;
      if (std::max(la, lb) < 0.02f) continue;
      float inner0 = std::max(A[s].x, B[s].x), inner1 = std::min(A[s].y, B[s].y), L = std::max(inner1 - inner0, 0.0f);
      for (int l = 0; l < layers; l++) {
        float z0 = mix(w0, w1, l / (float)layers), z1 = mix(w0, w1, (l + 1) / (float)layers);
        if (l == 0 && mi != 255) mat = mi;
        if (l == layers - 1 && mo != 255) mat = mo;
        std::vector<float> j;
        float len = bl * rnd(0.9f, 1.1f);
        int nb = std::max(1, (int)lroundf(L / len));
        if (nb > 1) {
          float shift = ((c + l) & 1) ? 0.5f : 0.0f;
          float step = L / nb;
          for (int k = (shift > 0 ? 0 : 1); k < nb; k++) {
            float x = inner0 + step * (k + shift) + rnd(-0.09f, 0.09f) * step;
            if (x > inner0 + 0.16f && x < inner1 - 0.16f) j.push_back(x);
          }
        }
        for (size_t k = 0; k <= j.size(); k++) {
          float a0 = k ? j[k - 1] : A[s].x, a1 = k < j.size() ? j[k] : A[s].y, b0 = k ? j[k - 1] : B[s].x,
                b1 = k < j.size() ? j[k] : B[s].y;
          if (a1 < a0) a0 = a1 = (a0 + a1) / 2;
          if (b1 < b0) b0 = b1 = (b0 + b1) / 2;
          float q0 = l == 0 ? rnd(-0.004f, 0.004f) : 0, q1 = l == layers - 1 ? rnd(-0.005f, 0.005f) : 0;
          f3 h[8] = {v3(a0, ya, z0 + q0), v3(a1, ya, z0 + q0), v3(b0, yb, z0 + q0), v3(b1, yb, z0 + q0),
                     v3(a0, ya, z1 + q1), v3(a1, ya, z1 + q1), v3(b0, yb, z1 + q1), v3(b1, yb, z1 + q1)};
          hexa(h);
        }
        mat = keep;
      }
    }
  };
  const float e = 5e-4f;
  for (int c = 0; c < nc; c++) {
    float ya = mix(v0, v1, c / (float)nc), yb = mix(v0, v1, (c + 1) / (float)nc);
    Spans A, B, M;
    for (int part = 0; part < 6; part++) {
      // a course is cut where an opening starts or closes inside it
      A.clear();
      B.clear();
      solid(ya + e, A);
      solid(yb - e, B);
      if (A.size() == B.size()) {
        lay(c, ya, yb, A, B);
        break;
      }
      float lo = ya + e, hi = yb - e;
      for (int k = 0; k < 18; k++) {
        float m = (lo + hi) / 2;
        M.clear();
        solid(m, M);
        if (M.size() == A.size()) lo = m;
        else hi = m;
      }
      M.clear();
      solid(lo, M);
      if (lo - ya > 2 * e && M.size() == A.size()) lay(c, ya, lo, A, M);
      ya = hi;
      if (yb - ya < 4 * e) break;
    }
  }
}
// Vault skin between two curves; the courses run from one curve to the other.
void Builder::web(const std::function<f3(float)>& A, const std::function<f3(float)>& B, f3 inside, float len, float cw,
                  float bl, float thick, float camber) {
  int nc = std::max(2, (int)lroundf(len / cw));
  auto P = [&](float u, float t) {
    f3 a = A(t), b = B(t);
    float w = simd_distance(a, b);
    f3 p = mix(a, b, u);
    p += norm(p - inside) * (camber * 4 * u * (1 - u) * std::min(w * 0.14f, 1.0f));
    return p;
  };
  auto N = [&](float u, float t) {
    float e = 0.02f;
    f3 du = P(std::min(u + e, 1.0f), t) - P(std::max(u - e, 0.0f), t),
       dt = P(u, std::min(t + e, 1.0f)) - P(u, std::max(t - e, 0.0f));
    f3 n = simd_cross(du, dt), out = norm(P(u, t) - inside);
    if (simd_length(n) < 1e-8f) return out;
    n = norm(n);
    return simd_dot(n, out) < 0 ? -n : n;
  };
  for (int c = 0; c < nc; c++) {
    float t0 = c / (float)nc, t1 = (c + 1) / (float)nc;
    float w = simd_distance(A((t0 + t1) / 2), B((t0 + t1) / 2));
    int nb = std::max(1, (int)lroundf(w / bl));
    float sh = (c & 1) ? 0.5f : 0.0f;
    std::vector<float> j = {0};
    if (nb > 1)
      for (int k = (sh > 0 ? 0 : 1); k < nb; k++) {
        float u = (k + sh) / nb + rnd(-0.08f, 0.08f) / nb;
        if (u > 0.12f / nb && u < 1 - 0.12f / nb) j.push_back(u);
      }
    j.push_back(1);
    for (size_t k = 0; k + 1 < j.size(); k++) {
      float u0 = j[k], u1 = j[k + 1];
      f3 q[4] = {P(u0, t0), P(u1, t0), P(u0, t1), P(u1, t1)}, n[4] = {N(u0, t0), N(u1, t0), N(u0, t1), N(u1, t1)}, h[8];
      if (simd_distance(q[0], q[1]) < 0.02f && simd_distance(q[2], q[3]) < 0.02f) continue;
      float d = rnd(-0.003f, 0.003f);
      for (int i = 0; i < 4; i++) {
        h[i] = q[i] + n[i] * d;
        h[i + 4] = q[i] + n[i] * thick;
      }
      hexa(h, 0.010f);
    }
  }
}
void Builder::glass(const std::vector<f2>& out, f3 o, f3 u, f3 v, f3 n, f2 size, int tex, float open) {
  uint8_t km = mat, kk = kind;
  mat = M_GLASS;
  kind = K_GLASS;
  Window w;
  w.o = xf.pt(o);
  w.u = xf.dir(u * size.x);
  w.v = xf.dir(v * size.y);
  w.n = norm(xf.dir(n));
  w.tex = tex;
  w.open = open;
  w.firstStone = (uint32_t)stones.size();
  begin();
  f2 c = v2(0, 0);
  for (f2 q : out) c += q / (float)out.size();
  uint32_t vc = vert(o + u * c.x + v * c.y), v0 = 0;
  for (size_t i = 0; i < out.size(); i++) {
    uint32_t k = vert(o + u * out[i].x + v * out[i].y);
    if (!i) v0 = k;
  }
  for (size_t i = 0; i < out.size(); i++) tri(vc, v0 + (uint32_t)i, v0 + (uint32_t)((i + 1) % out.size()), n, n, n);
  end();
  Stone& s = stones.back();
  w.t = s.t;
  for (uint32_t i = s.i0 / 3; i < (s.i0 + s.in) / 3; i++) prim[i].meta = M_GLASS | ((uint32_t)windows.size() << 8);
  windows.push_back(w);
  mat = km;
  kind = kk;
}

void Scene::add(Builder& b) {
  uint32_t vb = (uint32_t)pos.size(), ib = (uint32_t)idx.size(), sb = (uint32_t)stones.size(),
           wb = (uint32_t)windows.size();
  pos.insert(pos.end(), b.pos.begin(), b.pos.end());
  idx.reserve(idx.size() + b.idx.size());
  for (uint32_t i : b.idx) idx.push_back(i + vb);
  prim.reserve(prim.size() + b.prim.size());
  for (Prim p : b.prim) {
    if ((p.meta & 255) == M_GLASS) p.meta += wb << 8;
    prim.push_back(p);
  }
  for (Stone s : b.stones) {
    s.i0 += ib;
    s.v0 += vb;
    s.seed = s.v0;
    stones.push_back(s);
  }
  for (Window w : b.windows) {
    w.firstStone += sb;
    windows.push_back(w);
  }
  candles.insert(candles.end(), b.candles.begin(), b.candles.end());
}
