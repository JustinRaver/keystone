#include "record.h"
#include <cstring>
#include <dispatch/dispatch.h>
void Record::add(const Collapse& C, const Bay& B) {
  Frame f;
  if (last.empty()) {
    last.resize(B.body.size());
    for (size_t i = 0; i < last.size(); i++)
      last[i] = {{B.body[i].c.x, B.body[i].c.y, B.body[i].c.z}, {0, 0, 0, 32767}};
  }
  for (uint32_t i = 1; i < B.body.size(); i++)
    if (!B.body[i].fixed && !(C.gone[i] && std::find(taken.begin(), taken.end(), i) != taken.end())) {
      simd_float4 q = C.q[i].vector;
      Pose p{{C.x[i].x, C.x[i].y, C.x[i].z},
             {(int16_t)lroundf(q.x * 32767), (int16_t)lroundf(q.y * 32767), (int16_t)lroundf(q.z * 32767),
              (int16_t)lroundf(q.w * 32767)}};
      const Pose& w = last[i];
      int turn = 0;
      for (int k = 0; k < 4; k++) turn = std::max(turn, abs(p.q[k] - w.q[k]));
      if (simd_distance(C.x[i], v3(w.p[0], w.p[1], w.p[2])) > .0004f || turn > 14) {
        f.id.push_back(i);
        f.pose.push_back(p);
        last[i] = p;
      }
    }
  if (seen.size() != C.state.size()) seen.assign(C.state.size(), 0);
  for (size_t j = 0; j < seen.size(); j++)
    if (C.state[j] && !seen[j]) {
      seen[j] = 1;
      if (!frame.empty()) crack.push_back({frame.size() / 60.f, (uint32_t)j});
    }
  for (const Impact& i : C.impacts) {
    Knock k;
    memset((void*)&k, 0, sizeof k);
    k.t = frame.size() / 60.f;
    k.p.x = i.p.x;
    k.p.y = i.p.y;
    k.p.z = i.p.z;
    k.energy = i.energy;
    k.mass = i.mass;
    knock.push_back(k);
  }
  if (frame.size() % EVERY == 0) flow.push_back(flows(C.forces()));
  frame.push_back(std::move(f));
}
template <class T>
static void put(FILE* f, const std::vector<T>& v) {
  uint32_t n = (uint32_t)v.size();
  fwrite(&n, 4, 1, f);
  fwrite(v.data(), sizeof(T), n, f);
}
template <class T>
static bool get(FILE* f, std::vector<T>& v) {
  uint32_t n = 0;
  if (fread(&n, 4, 1, f) != 1 || n > 400000000u / sizeof(T)) return false;
  v.resize(n);
  return fread(v.data(), sizeof(T), n, f) == n;
}
static const uint32_t MAGIC = 0x4b464c36;
bool Record::save(const char* path) const {
  FILE* f = fopen(path, "wb");
  if (!f) return false;
  uint32_t h[5] = {MAGIC, bodies, beds, (uint32_t)frame.size(), (uint32_t)flow.size()};
  fwrite(h, 4, 5, f);
  float x[3] = {x0, x1, cell};
  fwrite(x, 4, 3, f);
  put(f, taken);
  put(f, still);
  put(f, knock);
  put(f, crack);
  for (auto& a : frame) {
    put(f, a.id);
    put(f, a.pose);
  }
  for (auto& a : flow) put(f, a);
  bool ok = !ferror(f);
  return fclose(f) == 0 && ok;
}
bool Record::load(const char* path) {
  FILE* f = fopen(path, "rb");
  if (!f) return false;
  uint32_t h[5];
  float x[3];
  bool ok = fread(h, 4, 5, f) == 5 && h[0] == MAGIC && fread(x, 4, 3, f) == 3;
  if (ok) {
    bodies = h[1];
    beds = h[2];
    x0 = x[0];
    x1 = x[1];
    cell = x[2];
    ok = get(f, taken) && get(f, still) && get(f, knock) && get(f, crack);
    frame.resize(ok ? h[3] : 0);
    for (auto& a : frame) ok = ok && get(f, a.id) && get(f, a.pose);
    flow.resize(ok ? h[4] : 0);
    for (auto& a : flow) ok = ok && get(f, a);
  }
  fclose(f);
  if (ok) sort();
  return ok;
}
void Record::sort() {
  first.assign(bodies + 1, 0);
  for (auto& f : frame)
    for (uint32_t i : f.id) first[i + 1]++;
  for (uint32_t i = 0; i < bodies; i++) first[i + 1] += first[i];
  track.resize(first[bodies]);
  std::vector<uint32_t> at(first.begin(), first.end() - 1);
  for (uint32_t k = 0; k < frame.size(); k++)
    for (size_t i = 0; i < frame[k].id.size(); i++) track[at[frame[k].id[i]]++] = {k, frame[k].pose[i]};
}
void Record::at(float t, const Bay& B, std::vector<simd_float4x4>& place, std::vector<uint8_t>& moved) const {
  place.assign(B.body.size(), matrix_identity_float4x4);
  moved.assign(B.body.size(), 0);
  if (frame.empty()) return;
  float s = clampf(t * 60, 0, frame.size() - 1.001f);
  const uint32_t k = (uint32_t)s;
  const float m = s - k;
  simd_float4x4* P = place.data();
  uint8_t* V = moved.data();
  const Bay* b = &B;
  dispatch_apply(16, dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0), ^(size_t part) {
    auto turn = [](const Pose& p) {
      return simd_normalize(simd_quaternion(p.q[0] / 32767.f, p.q[1] / 32767.f, p.q[2] / 32767.f, p.q[3] / 32767.f));
    };
    auto spot = [](const Pose& p) { return v3(p.p[0], p.p[1], p.p[2]); };
    for (size_t i = bodies * part / 16; i < bodies * (part + 1) / 16; i++) {
      // it has not moved yet
      const Step *a = track.data() + first[i], *e = track.data() + first[i + 1],
                 *n = std::upper_bound(a, e, k, [](uint32_t x, const Step& q) { return x < q.frame; });
      bool next = n < e && n->frame == k + 1;
      if (n == a && !next) continue;
      f3 c = b->body[i].c, p = c;
      simd_quatf q = simd_quaternion(0.f, 0.f, 0.f, 1.f);
      if (n > a) {
        p = spot(n[-1].pose);
        q = turn(n[-1].pose);
      }
      if (next) {
        p += (spot(n->pose) - p) * m;
        q = simd_slerp(q, turn(n->pose), m);
      }
      simd_float4x4 M = simd_matrix4x4(q);
      M.columns[3] = simd_make_float4(p - simd_act(q, c), 1);
      P[i] = M;
      V[i] = 1;
    }
  });
}
std::vector<Flow> Record::flowAt(float t) const {
  if (flow.empty()) return {};
  float s = clampf(t * 60 / EVERY, 0, flow.size() - 1.001f);
  int k = (int)s;
  float m = s - k;
  const auto &a = flow[k], &b = flow[std::min((size_t)k + 1, flow.size() - 1)];
  std::vector<Flow> o(a.size());
  for (size_t j = 0; j < o.size(); j++) {
    float A = a[j].push * (1 - m), C = b[j].push * m, N = A + C, w = N > 0 ? C / N : 0;
    auto mid = [&](int8_t x, int8_t y) { return (int8_t)(x + (y - x) * w); };
    o[j] = {(__fp16)N, mid(a[j].u, b[j].u), mid(a[j].v, b[j].v), mid(a[j].su, b[j].su), mid(a[j].sv, b[j].sv)};
  }
  return o;
}
