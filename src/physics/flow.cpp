#include "flow.h"
#include <cstdio>
#include <dispatch/dispatch.h>
static int8_t share(float x) { return (int8_t)lroundf(clampf(x, -1, 1) * 127); }
std::vector<Flow> flows(const std::vector<Bed>& f) {
  std::vector<Flow> o(f.size());
  for (size_t j = 0; j < f.size(); j++) {
    float N = 0, u = 0, v = 0;
    for (int k = 0; k < 4; k++) {
      float p = std::max(0.f, f[j][k]);
      N += p;
      u += (k == 0 || k == 3) ? p : -p;
      v += k < 2 ? p : -p;
    }
    o[j] = N > 1 ? Flow{(__fp16)std::min(60000.f, N / 1000), share(u / N), share(v / N), share(f[j][4] / N),
                        share(f[j][5] / N)}
                 : Flow{0, 0, 0, 0, 0};
  }
  return o;
}
Links::Links(const Bay& B) : first(B.body.size() + 1), item(2 * B.joint.size()) {
  for (auto& q : B.joint) first[q.a + 1]++, first[q.b + 1]++;
  for (size_t i = 1; i < first.size(); i++) first[i] += first[i - 1];
  std::vector<uint32_t> at(first.begin(), first.end() - 1);
  for (size_t j = 0; j < B.joint.size(); j++) {
    item[at[B.joint[j].a]++] = (uint32_t)j;
    item[at[B.joint[j].b]++] = (uint32_t)j;
  }
}
std::vector<Strut> strutsOf(const Bay& B, const Links& L, const std::vector<Flow>& f, float least,
                            const std::vector<simd_float4x4>* place) {
  const int PARTS = 96;
  std::vector<std::vector<Strut>> out(PARTS);
  auto* O = out.data();
  const Bay* b = &B;
  const Links* l = &L;
  const Flow* F = f.data();
  const simd_float4x4* M = place ? place->data() : nullptr;
  const size_t n = B.body.size();
  dispatch_apply(PARTS, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t part) {
    struct End {
      f3 p, d;
      float N, s;
    };
    End e[32];
    for (size_t i = std::max<size_t>(1, n * part / PARTS); i < n * (part + 1) / PARTS; i++) {
      int m = 0;
      for (uint32_t t = l->first[i]; t < l->first[i + 1] && m < 32; t++) {
        // forces on this block
        uint32_t j = l->item[t];
        const Flow& w = F[j];
        if (w.push < least * .5f) continue;
        const Joint& q = b->joint[j];
        End& x = e[m++];
        x.N = w.push;
        x.p = q.p + q.u * (w.u / 127.f * q.hu) + q.v * (w.v / 127.f * q.hv);
        x.d = norm(q.n + q.u * (w.su / 127.f) + q.v * (w.sv / 127.f)) * (q.b == i ? 1.f : -1.f);
        x.s = sqrtf(x.N);
        if (M) {
          const simd_float4x4& T = M[i];
          x.p = simd_mul(T, simd_make_float4(x.p, 1)).xyz;
          x.d = norm(simd_mul(T, simd_make_float4(x.d, 0)).xyz);
        }
      }
      // how well two beds oppose each other
      if (m < 2) continue;
      float K[32][32];
      for (int a = 0; a < m; a++) {
        K[a][a] = 0;
        for (int c = 0; c < a; c++) {
          f3 d = norm(e[c].p - e[a].p);
          float g = std::max(0.f, .5f * (simd_dot(d, e[a].d) - simd_dot(d, e[c].d)));
          K[a][c] = K[c][a] = g * g * g + 1e-4f;
        }
      }
      // shares that add up to the push of every bed
      for (int it = 0; it < 14; it++)
        for (int a = 0; a < m; a++) {
          float sum = 0;
          for (int c = 0; c < m; c++) sum += K[a][c] * e[c].s;
          e[a].s = sqrtf(e[a].s * e[a].N / std::max(sum, 1e-9f));
        }
      for (int a = 0; a < m; a++)
        for (int c = 0; c < a; c++) {
          float w = K[a][c] * e[a].s * e[c].s;
          if (w < least) continue;
          const End &x = e[a].p.y > e[c].p.y ? e[a] : e[c], &y = e[a].p.y > e[c].p.y ? e[c] : e[a];
          O[part].push_back({{x.p.x, x.p.y, x.p.z}, {y.p.x, y.p.y, y.p.z}, octEncode(x.d), octEncode(-y.d), w});
        }
    }
  });
  size_t total = 0;
  for (auto& v : out) total += v.size();
  std::vector<Strut> all;
  all.reserve(total);
  for (auto& v : out) all.insert(all.end(), v.begin(), v.end());
  return all;
}
static const uint32_t MAGIC = 0x4b4e5432;
void Network::weigh(const Bay& B, const std::vector<Bed>& f, const Scene& s) {
  // the force on b; a feels the opposite
  std::vector<double> down(B.body.size(), 0);
  for (size_t j = 0; j < B.joint.size(); j++) {
    const Joint& q = B.joint[j];
    float y = (q.n * (f[j][0] + f[j][1] + f[j][2] + f[j][3]) + q.u * f[j][4] + q.v * f[j][5]).y;
    down[y > 0 ? q.a : q.b] += fabsf(y);
  }
  press.clear();
  for (uint32_t i = 1; i < B.body.size(); i++)
    for (uint32_t k = 0; k < B.body[i].stoneN; k++) {
      f3 m = s.stones[B.stone[B.body[i].stone0 + k]].mid();
      press.push_back({{m.x, m.y, m.z}, (float)(down[i] / 1000)});
    }
}
bool Network::save(const char* path) const {
  FILE* f = fopen(path, "wb");
  if (!f) return false;
  uint32_t h[8] = {
      MAGIC, (uint32_t)sizeof(Strut), blocks, beds, cramps, rounds, (uint32_t)strut.size(), (uint32_t)press.size()};
  float x[2] = {tonnes, missing};
  fwrite(h, 4, 8, f);
  fwrite(x, 4, 2, f);
  fwrite(strut.data(), sizeof(Strut), strut.size(), f);
  fwrite(press.data(), sizeof(Press), press.size(), f);
  bool ok = !ferror(f);
  return fclose(f) == 0 && ok;
}
bool Network::load(const char* path) {
  FILE* f = fopen(path, "rb");
  if (!f) return false;
  uint32_t h[8];
  float x[2];
  bool ok = fread(h, 4, 8, f) == 8 && h[0] == MAGIC && h[1] == sizeof(Strut) && fread(x, 4, 2, f) == 2;
  if (ok) {
    blocks = h[2];
    beds = h[3];
    cramps = h[4];
    rounds = h[5];
    tonnes = x[0];
    missing = x[1];
    strut.resize(h[6]);
    press.resize(h[7]);
    ok = fread(strut.data(), sizeof(Strut), strut.size(), f) == strut.size() &&
         fread(press.data(), sizeof(Press), press.size(), f) == press.size();
  }
  fclose(f);
  return ok;
}
