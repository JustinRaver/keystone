// Command line checks of the masonry: blocks, beds, forces, collapse.
#include "../physics/record.h"
#include "../core/plan.h"
#include <chrono>
#include <cstdio>
#include <cstring>
static double now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
int known(bool print);
int main(int argc, char** argv) {
  if (argc > 1 && !strcmp(argv[1], "known")) {
    int bad = known(true);
    printf("%d wrong\n", bad);
    return bad != 0;
  }
  std::map<std::string, std::string> A;
  for (int i = 1; i + 1 < argc; i += 2) A[argv[i] + 2] = argv[i + 1];
  auto num = [&](const char* k, float d) { return A.count(k) ? strtof(A[k].c_str(), nullptr) : d; };
  double t0 = now();
  bool whole = A.count("whole");
  Scene s;
  buildCathedral(s, whole ? "nave,east,west" : "nave,fit");
  double t1 = now();
  float xp = -29.4f, half = num("bays", 1.5f) * plan::BL;
  Bay B = whole ? cutAll(s, num("cell", .085f)) : cutBay(s, xp - half, xp + half, num("cell", .085f));
  double t2 = now();
  printf("scene %.2f s, bay %.2f s\n", t1 - t0, t2 - t1);
  for (auto& l : B.log) printf("  %s\n", l.c_str());
  static const char* K[] = {"wall",    "pier",  "arch", "rib",    "web",   "buttress", "flyer",
                            "tracery", "glass", "roof", "timber", "floor", "ornament", "furniture"};
  std::map<int, std::array<double, 5>> k;
  for (size_t i = 1; i < B.body.size(); i++) {
    auto& q = k[B.body[i].kind];
    q[0]++;
    q[1] += B.body[i].mass / 1000;
    q[2] += B.body[i].stoneN;
    q[3] += B.body[i].fixed;
  }
  for (auto& j : B.joint) {
    if (j.a) k[B.body[j.a].kind][4]++;
    k[B.body[j.b].kind][4]++;
  }
  for (auto& e : k)
    printf("  %-10s %6.0f blocks %8.1f t  %7.0f stones  %4.0f without contact  %.1f beds for each\n", K[e.first],
           e.second[0], e.second[1], e.second[2], e.second[3], e.second[4] / e.second[0]);
  if (A.count("rounds")) {
    int cramps = 0;
    Balance R = A.count("plain") ? balance(B, (int)num("rounds", 300), 2e-6f, nullptr, true)
                                 : balanceWithCramps(B, cramps, true, (int)num("rounds", 600));
    if (A.count("plain")) {
      std::map<std::string, std::pair<double, int>> by;
      for (uint32_t i = 1; i < B.body.size(); i++)
        if (R.loose[i] > .04f * B.body[i].mass * 9.81f + 20) {
          const Body& q = B.body[i];
          char t[90];
          snprintf(t, 90, "%-9s x %4d y %3d z %3d", K[q.kind], (int)floorf(q.c.x / 8) * 8, (int)floorf(q.c.y / 8) * 8,
                   (int)floorf(fabsf(q.c.z) / 8) * 8);
          auto& e = by[t];
          e.first += R.loose[i] / 9810;
          e.second++;
        }
      std::vector<std::pair<double, std::string>> v;
      for (auto& e : by) v.push_back({e.second.first, e.first + "  blocks " + std::to_string(e.second.second)});
      std::sort(v.rbegin(), v.rend());
      for (size_t i = 0; i < v.size() && i < num("places", 30); i++)
        printf("  %8.1f t  %s\n", v[i].first, v[i].second.c_str());
    }
    printf("  %d of %zu beds have cramps\n", cramps, B.joint.size());
    {
      Links L(B);
      auto f = flows(R.f);
      for (float least : {.5f, 1.f, 2.f, 4.f}) {
        double a = now();
        auto v = strutsOf(B, L, f, least);
        printf("  %zu curves carry more than %.1f kN (%.2f s)\n", v.size(), least, now() - a);
      }
      if (A.count("network")) {
        Network W;
        W.blocks = (uint32_t)B.body.size() - 1;
        W.beds = (uint32_t)B.joint.size();
        W.cramps = cramps;
        W.rounds = R.rounds;
        W.tonnes = (float)(R.weight / 9810);
        W.missing = (float)R.missing;
        W.strut = strutsOf(B, L, f, num("least", 1));
        W.weigh(B, R.f, s);
        if (!W.save(A["network"].c_str())) printf("  the network could not be written\n");
      }
    }
    printf("  %d rounds, %.1f s (matrix %.3f s), weight %.0f t, ground carries %.0f t\n", R.rounds, R.seconds, R.factor,
           R.weight / 9810, R.ground / 9810);
    std::vector<std::array<double, 3>> per(16);
    std::vector<uint32_t> bad;
    for (uint32_t i = 1; i < B.body.size(); i++) {
      auto& e = per[B.body[i].kind];
      double own = B.body[i].mass * 9.81;
      e[0] += R.loose[i] / 9810;
      if (R.loose[i] > .3 * own) {
        e[1]++;
        bad.push_back(i);
      }
    }
    for (int i = 0; i < 14; i++)
      if (per[i][0] > 0) printf("  %-10s not carried %.2f t, %.0f blocks\n", K[i], per[i][0], per[i][1]);
    std::sort(bad.begin(), bad.end(), [&](uint32_t a, uint32_t b) { return R.loose[a] > R.loose[b]; });
    std::vector<int> nb(B.body.size());
    for (auto& j : B.joint) nb[j.a]++, nb[j.b]++;
    for (size_t i = 0; i < bad.size() && i < num("list", 24); i++) {
      const Body& q = B.body[bad[i]];
      const Stone& t = s.stones[B.stone[q.stone0]];
      printf("    %-9s at %6.2f %6.2f %6.2f  %7.1f kg  missing %7.1f kg  beds %d  size %.2f %.2f %.2f  stones %u\n",
             K[q.kind], q.c.x, q.c.y, q.c.z, q.mass, R.loose[bad[i]] / 9.81, nb[bad[i]], t.hi.x - t.lo.x,
             t.hi.y - t.lo.y, t.hi.z - t.lo.z, q.stoneN);
    }
    if (A.count("secs")) {  // let it stand, or take stones away and watch
      std::vector<Box> around;
      if (A.count("around"))
        for (int e = 0; e < 2; e++) {
          Bay N = cutBay(s, e ? B.x1 : B.x0 - 7.4f, e ? B.x1 + 7.4f : B.x0, num("cell", .085f));
          for (Box b : N.box) {
            b.body = 0;
            around.push_back(b);
          }
        }
      Collapse C(B, R, around, (int)num("threads", 10));
      Record rec;
      rec.x0 = B.x0;
      rec.x1 = B.x1;
      rec.cell = num("cell", .085f);
      rec.bodies = (uint32_t)B.body.size();
      rec.beds = (uint32_t)B.joint.size();
      rec.still = flows(R.f);
      int sub = (int)num("sub", 4);
      std::vector<uint32_t> out;
      std::string what = A.count("take") ? A["take"] : "";
      for (uint32_t i = 1; i < B.body.size(); i++) {
        const Body& q = B.body[i];
        if (what == "flyers" && q.kind == K_FLYER && fabsf(q.c.x + 29.4f) < 1 && q.c.z > 0) out.push_back(i);
        if (what == "allflyers" && q.kind == K_FLYER && q.c.z > 0) out.push_back(i);
        if (what == "pier" && q.kind == K_PIER && fabsf(q.c.x + 29.4f) < 1.2f && fabsf(q.c.z - 7.2f) < 1.2f &&
            q.c.y > 2 && q.c.y < 6)
          out.push_back(i);
        if (what == "boss" && simd_length(q.c - v3(-25.7f, 38.6f, 0)) < .7f) out.push_back(i);
      }
      if (A.count("judge")) {  // is there any balance without these stones?
        Bay B2 = B;
        std::vector<uint8_t> cut(B.body.size());
        for (uint32_t i : out) {
          cut[i] = 1;
          B2.body[i].fixed = true;
        }
        Balance S2 = R;
        S2.f.clear();
        std::vector<Joint> keep;
        for (size_t j = 0; j < B.joint.size(); j++) {
          const Joint& g = B.joint[j];
          if (cut[g.a] || cut[g.b]) continue;
          keep.push_back(g);
          S2.f.push_back(R.f[j]);
        }
        B2.joint = keep;
        for (int pass = 0; pass < (int)num("judge", 4); pass++) {
          S2 = balance(B2, 500, 2e-6f, &S2);
          std::map<int, std::array<double, 2>> by;
          int bad = 0;
          for (uint32_t i = 1; i < B2.body.size(); i++) {
            if (S2.loose[i] > .05 * B2.body[i].mass * 9.81 + 20) bad++;
            by[B2.body[i].kind][0] += S2.loose[i] / 9810;
          }
          printf("    without them, after %d rounds: %.4f %% of the weight has no balance, %d stones;",
                 500 * (pass + 1), S2.missing * 100, bad);
          for (auto& e : by)
            if (e.second[0] > .05) printf(" %s %.2f t", K[e.first], e.second[0]);
          printf("\n");
        }
      }
      printf("  taking away %zu blocks; the matrix has %s\n", out.size(), C.about().c_str());
      for (uint32_t i : out) C.remove(i);
      rec.taken = out;
      if (A.count("save")) rec.add(C, B);
      double a = now();
      int frames = (int)(num("secs", 2) * 60);
      for (int f = 0; f < frames; f++) {
        C.step(1 / 60.f, sub);
        if (A.count("save")) {
          rec.add(C, B);
          if (f % 60 == 59) rec.save(A["save"].c_str());
        }
        if (A.count("who") && f % 5 == 4) {
          std::vector<std::pair<float, uint32_t>> v;
          for (uint32_t i = 1; i < B.body.size(); i++)
            if (!B.body[i].fixed && simd_length(C.x[i] - B.body[i].c) < .04f) {
              f3 w = C.speed(i), t = C.turn(i);
              v.push_back({num("who", 1) > 1 ? simd_length(w) + .2f * simd_length(t)
                                             : .5f * B.body[i].mass * simd_length_squared(w) +
                                                   .5f * simd_dot(t, simd_mul(B.body[i].I, t)),
                           i});
            }
          std::sort(v.rbegin(), v.rend());
          printf("  %.3f s\n", C.time);
          for (int k = 0; k < 6; k++) {
            const Body& q = B.body[v[k].second];
            f3 w = C.speed(v[k].second), t = C.turn(v[k].second);
            printf("     %8.2f J %-9s %u at %.2f %.2f %.2f mass %.0f v %.4f %.4f %.4f w %.4f %.4f %.4f\n", v[k].first,
                   K[q.kind], v[k].second, q.c.x, q.c.y, q.c.z, q.mass, w.x, w.y, w.z, t.x, t.y, t.z);
          }
        }
        if (A.count("cracks")) {
          static std::vector<uint8_t> was;
          was.resize(C.state.size());
          static std::map<std::string, int> where;
          for (size_t j = 0; j < was.size(); j++)
            if (C.state[j] && !was[j]) {
              was[j] = 1;
              const Joint& g = B.joint[j];
              char t[80];
              snprintf(t, 80, "%s %s y%02d", K[B.body[g.b].kind],
                       g.p.z > 5    ? "south"
                       : g.p.z < -5 ? "north"
                                    : "middle",
                       (int)(g.p.y / 6) * 6);
              where[t]++;
            }
          if (f % 15 == 14) {
            std::vector<std::pair<int, std::string>> v;
            for (auto& e : where) v.push_back({e.second, e.first});
            std::sort(v.rbegin(), v.rend());
            printf("   %.2f s, new cracks:", C.time);
            for (size_t i = 0; i < v.size() && i < 7; i++) printf(" %d %s,", v[i].first, v[i].second.c_str());
            printf(" | rounds %d, impacts %zu\n", C.rounds, C.impacts.size());
            where.clear();
          }
        }
        static std::vector<uint8_t> told;
        told.resize(B.body.size());
        if (A.count("first"))
          for (uint32_t i = 1; i < B.body.size(); i++)
            if (!told[i] && !C.gone[i] && simd_length(C.x[i] - B.body[i].c) > .05f &&
                std::count(told.begin(), told.end(), 1) < num("first", 10)) {
              told[i] = 1;
              const Body& q = B.body[i];
              printf("      %.2f s: %s of %.0f kg at %.2f %.2f %.2f moves %.2f %.2f %.2f, speed %.2f\n", C.time,
                     K[q.kind], q.mass, q.c.x, q.c.y, q.c.z, C.x[i].x - q.c.x, C.x[i].y - q.c.y, C.x[i].z - q.c.z,
                     simd_length(C.speed(i)));
            }
        if (f % std::max(1, frames / 12) == 0 || f + 1 == frames) {
          float far = 0, drop = 0;
          int mv = 0;
          for (uint32_t i = 1; i < B.body.size(); i++)
            if (!C.gone[i]) {
              float d = simd_length(C.x[i] - B.body[i].c);
              far = std::max(far, d);
              mv += d > .05f;
              drop += (B.body[i].c.y - C.x[i].y) * B.body[i].mass * 9.81f / 1e6f;
            }
          printf(
              "    %5.2f s: %5d blocks moved more than 5 cm, farthest %6.3f m, fastest %6.3f m/s, rounds %5d, cracked "
              "%5d, open %5d, contacts %5d, energy %8.4f MJ, motion %8.5f MJ\n",
              C.time, mv, far, C.fastest, C.rounds, C.cracked, C.open, C.touching, drop, C.motion);
        }
      }
      if (A.count("save") && !rec.save(A["save"].c_str())) printf("  the recording could not be written\n");
      double w = now() - a;
      printf(
          "  %.2f s of time in %.2f s: each step %.1f ms (finding contacts %.1f, contacts %.1f, matrix %.1f, rounds "
          "%.1f), %.1f rounds for each part of a step\n",
          C.time, w, w / frames * 1e3, C.tHit / frames * 1e3, C.tTouch / frames * 1e3, C.tMatrix / frames * 1e3,
          C.tRounds / frames * 1e3, (double)C.rounds / frames / sub);
    }
  }
}
