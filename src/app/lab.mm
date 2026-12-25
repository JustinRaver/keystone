// Measures the live picture: how close it comes to the true one, and how it looks after each cut of the film.
#include "film.h"
#include "fall.h"
#include <map>
#include <sstream>

using Args = std::map<std::string, std::string>;
static float num(const Args& A, const char* k, float d) {
  auto i = A.find(k);
  return i == A.end() ? d : strtof(i->second.c_str(), nullptr);
}

struct Lab {
  Renderer& R;
  const Scene& s;
  Fall* fall;
  const Film& film;
  int w = 1600, h = 900;
  double draw(const Moment& n, const Moment& before, const Quality& q, bool cut) {  // gives the milliseconds of the GPU
    @autoreleasepool {
      R.ripples.clear();
      id<MTLCommandBuffer> cb = [R.queue commandBuffer];
      present(R, s, fall, cb, n, before, true);
      R.encode(cb, n.view, n.weather, q, (float)n.clock, cut);
      [cb commit];
      [cb waitUntilCompleted];
      return (cb.GPUEndTime - cb.GPUStartTime) * 1e3;
    }
  }
  std::vector<float> blocks(const std::vector<uint8_t>& px, int size) const {
    // mean colours, so that single grains do not count
    const int X = w / size, Y = h / size;
    std::vector<float> b(X * Y * 3);
    for (int y = 0; y < Y * size; y++)
      for (int x = 0; x < X * size; x++)
        for (int c = 0; c < 3; c++)
          b[(y / size * X + x / size) * 3 + c] += px[((size_t)y * w + x) * 4 + c] / float(size * size);
    return b;
  }
  static double apart(const std::vector<float>& a, const std::vector<float>& b) {
    double e = 0;
    for (size_t i = 0; i < a.size(); i++) e += (a[i] - b[i]) * (a[i] - b[i]);
    return sqrt(e / a.size());
  }
};

// --truth DIR --at 50,82: the true picture is the plain average of 500 paths for each point; it stays in DIR for the
// next time. The live one is the last of --fx pictures at the same exposure
static int truth(Lab& L, const Args& A) {
  Renderer& R = L.R;
  const int w = L.w, h = L.h, n = std::max(2, (int)num(A, "fx", 60));
  const float up = num(A, "up", 1.5f);
  const std::string dir = A.at("truth"), out = A.count("o") ? A.at("o") : "";
  double sum[3] = {};
  int count = 0;
  R.post.grain = 0;
  std::stringstream list(A.count("at") ? A.at("at") : "50,55,82,103,131,138");
  std::string t;
  [[NSFileManager defaultManager] createDirectoryAtPath:@(dir.c_str())
                            withIntermediateDirectories:YES
                                             attributes:nil
                                                  error:nil];
  while (std::getline(list, t, ',')) {
    const Moment m = L.film.at(atof(t.c_str()));
    const std::string raw = dir + "/" + t + ".raw";
    std::vector<uint8_t> want((size_t)w * h * 4), got, before;
    float exposure;
    f3 balance;
    FILE* f = fopen(raw.c_str(), "rb");
    if (!f) {
      R.autoExposure = true;
      R.holdBalance = false;
      R.resize(w, h, w, h, false);
      R.resetLight();
      Quality q;
      q.accum = true;
      q.spp = 2;
      q.cacheN = 256;
      // the first 60 pictures only fill the stored light
      for (int i = 0; i < 310; i++) {
        q.cacheRate = i < 60 ? 1 : .3f;
        L.draw(m, m, q, i == 0 || i == 60);
      }
      R.readPixels(want);
      exposure = R.exposure;
      balance = R.balance;
      R.savePNG(dir + "/" + t + "-true.png");
      f = fopen(raw.c_str(), "wb");
      if (!f) {
        fprintf(stderr, "cannot write %s\n", raw.c_str());
        return 1;
      }
      fwrite(&exposure, 4, 1, f);
      fwrite(&balance, 16, 1, f);
      fwrite(want.data(), 1, want.size(), f);
    } else if (fread(&exposure, 4, 1, f) != 1 || fread(&balance, 16, 1, f) != 1 ||
               fread(want.data(), 1, want.size(), f) != want.size()) {
      fprintf(stderr, "%s is not complete\n", raw.c_str());
      return 1;
    }
    fclose(f);
    R.autoExposure = false;
    R.exposure = exposure;
    R.balance = balance;
    R.holdBalance = true;
    R.resize((int)(w / up), (int)(h / up), w, h, true);
    R.resetLight();
    Quality q;
    q.spp = (int)num(A, "spp", 1);
    q.cacheRate = num(A, "rate", q.cacheRate);
    q.lights = (int)num(A, "lights", q.lights);
    q.bounces = (int)num(A, "bounces", q.bounces);
    double ms = 0;
    for (int i = 0; i < n; i++) {
      ms += L.draw(m, m, q, i == 0) / n;
      if (i == n - 2) R.readPixels(before);
    }
    R.readPixels(got);
    if (out.size()) R.savePNG(out + "-" + t + ".png");
    const auto a = L.blocks(want, 8), b = L.blocks(got, 8);
    const int X = w / 8, Y = h / 8;
    double light = 0, own = 0, both = 0, unrest = 0;
    for (size_t i = 0; i < a.size(); i++) light += (b[i] - a[i]) / a.size();
    auto edge = [&](const std::vector<float>& v, int x, int y) {
      auto at = [&](int p, int q) { return v[(q * X + p) * 3 + 1]; };
      return at(x, y) - (at(x - 1, y) + at(x + 1, y) + at(x, y - 1) + at(x, y + 1)) / 4;
    };
    for (int y = 1; y + 1 < Y; y++)
      for (int x = 1; x + 1 < X; x++) {
        const double p = edge(a, x, y);
        own += p * p;
        both += p * edge(b, x, y);
      }
    for (size_t i = 0; i < got.size(); i++)
      if (i % 4 < 3) {
        const double d = got[i] - before[i];
        unrest += d * d;
      }
    const double r[] = {Lab::apart(a, b), 100 * both / own, sqrt(unrest / (got.size() * .75))};
    for (int i = 0; i < 3; i++) sum[i] += r[i];
    count++;
    fprintf(stderr, "%6s s: difference %5.2f of 255, brightness %+5.2f, detail kept %3.0f %%, unrest %.2f, %.1f ms\n",
            t.c_str(), r[0], light, r[1], r[2], ms);
  }
  fprintf(stderr, "    mean: difference %5.2f of 255, detail kept %3.0f %%, unrest %.2f\n", sum[0] / count,
          sum[1] / count, sum[2] / count);
  return 0;
}

// --cuts DIR: plays the seconds round each cut as the app does, at 60 pictures a second, and compares single pictures
// with the finished ones
static int cuts(Lab& L, const Args& A) {
  Renderer& R = L.R;
  const Film& F = L.film;
  const std::string dir = A.at("cuts");
  const double dt = 1 / 60.0, lead = 4.5;
  const std::vector<int> at = {1, 6, 12, 20, 40, 80};
  const int only = (int)num(A, "cut", -1);
  std::vector<double> all(at.size());
  int count = 0;
  R.wholeSky = false;
  R.prepare();
  R.resize(L.w * 2 / 3, L.h * 2 / 3, L.w, L.h, true);
  [[NSFileManager defaultManager] createDirectoryAtPath:@(dir.c_str())
                            withIntermediateDirectories:YES
                                             attributes:nil
                                                  error:nil];
  auto blocks = [&](const std::string& name) {
    std::vector<uint8_t> px;
    R.readPixels(px);
    R.savePNG(dir + "/cut" + name + ".jpg");
    return L.blocks(px, 50);
  };
  for (int k = 1; k < F.shots(); k++)
    if (only < 0 || k == only) {
      const double T = F.start(k);
      std::vector<std::vector<float>> seen;
      double worst = 0, sum = 0, first = 0;
      int n = 0;
      R.resetLight();
      Moment last = F.at(T - lead);
      for (int i = -(int)(lead / dt); i <= at.back(); i++) {
        const Moment m = F.at(T + i * dt);
        const bool cut = m.shot != last.shot;
        if (cut) meet(R, F, m);
        foresee(R, F, m);
        const double ms = L.draw(m, cut ? m : last, Quality(), cut);
        last = m;
        if (i > -180 && i < 0) {
          sum += ms;
          n++;
          worst = std::max(worst, ms);
        }
        if (cut) first = ms;
        if (std::find(at.begin(), at.end(), i) != at.end())
          seen.push_back(blocks(std::to_string(k) + "-" + std::to_string(i)));
      }
      fprintf(stderr, "%2d %-24s before %5.1f ms, longest %5.1f; first picture %5.1f; difference", k, F.name(k),
              sum / n, worst, first);
      for (size_t j = 0; j < at.size(); j++) {
        const Moment m = F.at(T + at[j] * dt);
        R.resetLight();
        for (int i = 0; i < 150; i++) {
          Quality q;
          q.cacheRate = i < 100 ? .4f : .08f;
          L.draw(m, m, q, i == 0);
        }
        const double e = Lab::apart(blocks(std::to_string(k) + "-" + std::to_string(at[j]) + "-finished"), seen[j]);
        all[j] += e;
        fprintf(stderr, " %5.1f", e);
      }
      fprintf(stderr, "\n");
      count++;
    }
  fprintf(stderr, "mean difference of 255 after 1, 6, 12, 20, 40 and 80 pictures:");
  for (double e : all) fprintf(stderr, " %5.1f", e / std::max(1, count));
  fprintf(stderr, "\n");
  return 0;
}
// --pace 1.5,2.2,3: plays --from to --to of a film as the app does, at these inner sizes, and gives the time of each
// step
static int pace(Lab& L, const Args& A) {
  Renderer& R = L.R;
  const Film& F = L.film;
  const double from = num(A, "from", 0), to = num(A, "to", F.length), dt = 1 / 60.0;
  R.wholeSky = false;
  R.prepare();
  std::stringstream list(A.at("pace"));
  std::string s;
  std::vector<std::string> names;
  std::map<std::string, std::vector<double>> all;
  int col = 0;
  for (; std::getline(list, s, ','); col++) {
    const float up = atof(s.c_str());
    R.resize((int)(L.w / up) & ~1, (int)(L.h / up) & ~1, L.w, L.h, true);
    R.resetLight();
    Moment last = F.at(from);
    std::map<std::string, double> sum;
    int n = 0;
    double longest = 0;
    for (double t = from; t < to; t += dt) {
      const Moment m = F.at(t);
      const bool cut = t == from || m.shot != last.shot;
      if (cut) meet(R, F, m);
      R.profile = true;
      const double ms = L.draw(m, cut ? m : last, Quality(), cut);
      usleep(1500);
      last = m;
      if (t < from + .5) continue;
      n++;
      longest = std::max(longest, ms);
      double parts = 0;
      for (auto& p : R.passes) {
        if (std::find(names.begin(), names.end(), p.first) == names.end()) names.push_back(p.first);
        sum[p.first] += p.second;
        if (p.first != "whole frame") parts += p.second;
      }
      sum["other work"] += ms - parts;
    }
    for (auto& p : sum) {
      auto& v = all[p.first];
      v.resize(col);
      v.push_back(p.second / n);
    }
    auto& v = all["longest"];
    v.resize(col);
    v.push_back(longest);
  }
  names.push_back("other work");
  names.push_back("longest");
  for (auto& k : names) {
    fprintf(stderr, "  %-16s", k.c_str());
    for (double v : all[k]) fprintf(stderr, " %6.2f", v);
    fprintf(stderr, " ms\n");
  }
  return 0;
}
int lab(Renderer& R, const Scene& s, Fall* fall, const Film& film, const Args& A) {
  Lab L{R, s, fall, film};
  R.fresh = num(A, "fresh", 1);
  return A.count("truth") ? truth(L, A) : A.count("pace") ? pace(L, A) : cuts(L, A);
}
