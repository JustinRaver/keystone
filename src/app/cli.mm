// Headless tool: stills, timings and films from the same renderer that the app uses.
#import "../render/renderer.h"
#include "../core/plan.h"
#include "../render/mixer.h"
#include "film.h"
#include "cards.h"
#include "sound.h"
#include "fall.h"
#import <ImageIO/ImageIO.h>
#include <map>
#include <sstream>

static double now() { return CFAbsoluteTimeGetCurrent(); }
// Level, stereo likeness and balance of six bands for every section of the piece
static void listen(const Wave& L, const Wave& R) {
  struct Sec {
    const char* n;
    double a, b;
  };
  static const Sec S[] = {{"I chant", 1, 5},      {"II organum", 5, 9},   {"III four voices", 9, 13},
                          {"IV figure", 13, 19},  {"V grand", 19, 23},    {"V chord", 23, 24.4},
                          {"VI light", 24.4, 34}, {"VII night", 34, 38},  {"VII tutti", 38, 42},
                          {"VIII final", 42, 47}, {"VIII chord", 47, 49}, {"tail", 50, 53}};
  float pk = 0;
  for (size_t i = 0; i < L.size(); i++) pk = std::max({pk, fabsf(L[i]), fabsf(R[i])});
  fprintf(stderr, "peak %.3f\n", pk);
  static const float F[] = {90, 250, 600, 1500, 4000};
  for (const Sec& q : S) {
    size_t a = (size_t)((q.a - 1) * BAR * SR), b = std::min(L.size(), (size_t)((q.b - 1) * BAR * SR));
    double e = 0, el = 0, er = 0, lr = 0, bd[6] = {}, z[5][2] = {};
    float p = 0;
    for (size_t i = a; i < b; i++) {
      double l = L[i], r = R[i], m = (l + r) / 2, lo = 0;
      e += (l * l + r * r) / 2;
      el += l * l;
      er += r * r;
      lr += l * r;
      p = std::max({p, fabsf(L[i]), fabsf(R[i])});
      for (int k = 0; k < 5; k++) {
        double c = 1 - exp(-6.2832 * F[k] / SR);
        z[k][0] += c * (m - z[k][0]);
        z[k][1] += c * (z[k][0] - z[k][1]);
        bd[k] += (z[k][1] - lo) * (z[k][1] - lo);
        lo = z[k][1];
      }
      bd[5] += (m - lo) * (m - lo);
    }
    double n = b - a, t = 0;
    for (double x : bd) t += x;
    fprintf(stderr,
            "%-16s rms %6.1f dB  peak %.2f  likeness %.2f  <90 %5.1f  250 %5.1f  600 %5.1f  1.5k %5.1f  4k %5.1f  "
            "above %5.1f\n",
            q.n, 10 * log10(e / n + 1e-12), p, lr / sqrt(el * er + 1e-20), 10 * log10(bd[0] / t), 10 * log10(bd[1] / t),
            10 * log10(bd[2] / t), 10 * log10(bd[3] / t), 10 * log10(bd[4] / t), 10 * log10(bd[5] / t));
  }
}
static void cards(std::vector<uint8_t>& px, int w, int h, const Moment& m) {
  // the lines over the picture, as the app shows them
  if (m.end <= 0 && m.said <= 0) return;
  CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  CGContextRef c = CGBitmapContextCreate(px.data(), w, h, 8, w * 4, cs,
                                         (uint32_t)kCGImageAlphaNoneSkipFirst | (uint32_t)kCGBitmapByteOrder32Little);
  drawCards(c, w, h, m);
  CGContextRelease(c);
  CGColorSpaceRelease(cs);
}
int check(Renderer& R, id<MTLDevice> dev, NSString* lib, const Scene& s, Fall* fall);
int lab(Renderer& R, const Scene& s, Fall* fall, const Film& film, const std::map<std::string, std::string>& A);
int main(int argc, char** argv) {
  @autoreleasepool {
    std::map<std::string, std::string> A;
    for (int i = 1; i + 1 < argc; i += 2) A[argv[i] + 2] = argv[i + 1];
    auto num = [&](const char* k, float d) { return A.count(k) ? strtof(A[k].c_str(), nullptr) : d; };
    auto vec = [&](const char* k, f3 d) {
      if (!A.count(k)) return d;
      float x, y, z;
      sscanf(A[k].c_str(), "%f,%f,%f", &x, &y, &z);
      return v3(x, y, z);
    };
    double t0 = now();
    Scene s;
    buildCathedral(s, A.count("only") ? A["only"] : "");
    double t1 = now();
    NSString* dir = [[[NSBundle mainBundle] executablePath] stringByDeletingLastPathComponent];
    Renderer R(MTLCreateSystemDefaultDevice(), [dir stringByAppendingPathComponent:@"keystone.metallib"],
               num("live", 0) == 0 && !A.count("cuts") && !A.count("truth") && !A.count("pace"));
    R.setScene(s);
    std::vector<std::vector<uint8_t>> px;
    R.rippleGain = num("ripples", R.rippleGain);
    if (A.count("contrast")) R.post.contrast = num("contrast", 1.28f);
    if (A.count("saturation")) R.post.saturation = num("saturation", 1.32f);
    const int GW = (int)num("glass", 2048), GH = GW;
    paintGlass(GW, GH, px);
    R.setGlass(GW, GH, (int)px.size(), px);
    if (A.count("sheet")) {  // flat view of one painted window
      int k = atoi(A["sheet"].c_str());
      CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
      CGContextRef x = CGBitmapContextCreate(px[k].data(), GW, GH, 8, GW * 4, cs, (uint32_t)kCGImageAlphaNoneSkipLast);
      CGImageRef im = CGBitmapContextCreateImage(x);
      CGImageDestinationRef d = CGImageDestinationCreateWithURL(
          (__bridge CFURLRef)[NSURL fileURLWithPath:@(A["o"].c_str())], CFSTR("public.png"), 1, NULL);
      CGImageDestinationAddImage(d, im, NULL);
      CGImageDestinationFinalize(d);
      return 0;
    }
    double t2 = now();
    fprintf(stderr, "stones %zu, triangles %.2f M, windows %zu, candles %zu | masonry %.2f s, upload %.2f s\n",
            s.stones.size(), s.idx.size() / 3e6, s.windows.size(), s.candles.size(), t1 - t0, t2 - t1);
    {
      Network net;
      if (net.load("build/data/church.net")) R.setNetwork(net.strut, -40.5f, -18.3f);
    }
    if (A.count("bench")) {
      R.bench();
      return 0;
    }
    Fall fall;
    bool canFall = false;
    {
      std::string rec = A.count("rec") ? A["rec"] : A["program"] == "fall" ? "build/data/fall.rec" : "";
      if (rec.size()) {
        double a = now();
        canFall = fall.open(s, *R.order, rec.c_str());
        fprintf(
            stderr,
            canFall ? "the fall is %.1f s long, read in %.2f s\n" : "this recording does not belong to the building\n",
            canFall ? fall.length() : 0, now() - a);
        if (!canFall) return 1;
        fall.ready(R);
      }
    }
    const std::string program = A.count("program") ? A["program"] : "";
    const Film& film = program == "fall" ? theFall() : program == "dusk" ? theDusk() : theFilm();
    if (A.count("strip")) {  // stills of the film, some seconds apart, on one sheet: the quick way to judge it
      int w = (int)num("w", 480), h = w * 9 / 16, cols = (int)num("cols", 4), warm = (int)num("warm", 14);
      double every = num("every", 2.5f), from = num("from", 0), to = std::min<double>(num("to", 1e6), film.length);
      R.wholeSky = true;
      R.resize(w, h, w, h, true);
      std::vector<double> at;
      for (double t = from + num("off", .6f); t < to; t += every) at.push_back(t);
      int rows = ((int)at.size() + cols - 1) / cols;
      std::vector<uint8_t> sheet((size_t)cols * w * rows * h * 4, 20), one;
      double t9 = now();
      for (size_t k = 0; k < at.size(); k++) {
        @autoreleasepool {
          double t = at[k];
          int shot = film.at(t).shot;
          R.resetLight();
          for (int i = 0; i < warm; i++) {
            double tt = std::max(film.start(shot), t - (warm - 1 - i) / 30.0);
            Moment n = film.at(tt), p = film.at(std::max(film.start(shot), tt - 1 / 30.0));
            id<MTLCommandBuffer> cb = [R.queue commandBuffer];
            present(R, s, canFall ? &fall : nullptr, cb, n, p);
            Quality q;
            q.cacheRate = .3f;
            R.encode(cb, n.view, n.weather, q, (float)tt, i == 0);
            [cb commit];
            [cb waitUntilCompleted];
          }
          R.readPixels(one);
          cards(one, w, h, film.at(t));
          size_t cx = k % cols * w, cy = k / cols * h;
          for (int y = 0; y < h; y++)
            memcpy(&sheet[((cy + y) * cols * w + cx) * 4], &one[(size_t)y * w * 4], w * 4 - 8);
        }
      }
      CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
      CGContextRef x =
          CGBitmapContextCreate(sheet.data(), cols * w, rows * h, 8, cols * w * 4, cs,
                                (uint32_t)kCGImageAlphaNoneSkipFirst | (uint32_t)kCGBitmapByteOrder32Little);
      CGImageRef im = CGBitmapContextCreateImage(x);
      CGImageDestinationRef d = CGImageDestinationCreateWithURL(
          (__bridge CFURLRef)[NSURL fileURLWithPath:@(A["strip"].c_str())], CFSTR("public.png"), 1, NULL);
      CGImageDestinationAddImage(d, im, NULL);
      CGImageDestinationFinalize(d);
      fprintf(stderr, "%zu stills in %.1f s\n", at.size(), now() - t9);
      return 0;
    }
    if (A.count("truth") || A.count("cuts") || A.count("pace")) return lab(R, s, canFall ? &fall : nullptr, film, A);
    if (A.count("film")) {  // renders the film, or a part of it, straight into the video encoder
      int w = (int)num("w", 1920), h = (int)num("h", 1080), fps = (int)num("fps", 30);
      float up = num("up", 1);
      double from = num("from", 0), to = std::min<double>(num("to", 1e6), film.length);
      int spp = (int)num("spp", 1);
      R.wholeSky = true;
      std::string cmd = "ffmpeg -v error -y -f rawvideo -pix_fmt bgra -s " + std::to_string(w) + "x" +
                        std::to_string(h) + " -r " + std::to_string(fps) + " -i - ";
      if (A.count("sound"))
        cmd += "-ss " + std::to_string(from) + " -i " + A["sound"] + " -c:a aac -b:a 256k -shortest ";
      cmd += "-vf scale=out_color_matrix=bt709:out_range=tv -colorspace bt709 -color_primaries bt709 -color_trc "
             "iec61966-2-1 " +
             (A.count("codec") ? A["codec"]
                               : "-c:v hevc_videotoolbox -profile:v main10 -pix_fmt p010le -b:v 24M -tag:v hvc1") +
             " -movflags +faststart " + A["film"];
      FILE* pipe_ = popen(cmd.c_str(), "w");
      if (!pipe_) return 1;
      R.resize((int)(w / up), (int)(h / up), w, h, true);
      std::vector<uint8_t> px2;
      int shot = -1;
      double t9 = now();
      int frames = 0;
      for (int f = (int)ceil(from * fps); f < to * fps; f++) {
        @autoreleasepool {
          double t = f / (double)fps;
          Moment m = film.at(t);
          bool cut = m.shot != shot;
          Quality q;
          q.spp = spp;
          q.lights = (int)num("lights", 1);
          q.bounces = (int)num("bounces", 1);
          q.cacheRate = .2f;
          int warm = cut ? 24 : 1;
          if (cut) R.resetLight();
          shot = m.shot;
          double dt = 1.0 / fps;
          for (int i = 0; i < warm; i++) {
            double tt = t - (warm - 1 - i) * dt;
            if (cut && tt < film.start(shot)) tt = t;
            Moment n = film.at(tt), p = film.at(std::max(film.start(shot), tt - dt));
            id<MTLCommandBuffer> cb = [R.queue commandBuffer];
            present(R, s, canFall ? &fall : nullptr, cb, n, p);
            R.encode(cb, n.view, n.weather, q, (float)tt, cut && i == 0);
            [cb commit];
            [cb waitUntilCompleted];
          }
          R.readPixels(px2);
          cards(px2, w, h, m);
          if (fwrite(px2.data(), 1, px2.size(), pipe_) != px2.size()) {
            fprintf(stderr, "the encoder stopped\n");
            pclose(pipe_);
            return 1;
          }
          frames++;
          if (cut) { fprintf(stderr, "%6.2f s  %s\n", t, film.name(shot)); }
        }
      }
      int rc = pclose(pipe_);
      fprintf(stderr, "%d frames in %.1f s, encoder exit %d\n", frames, now() - t9, rc);
      return rc != 0;
    }
    if (A.count("song")) {  // the whole piece, heard through the building at every stage of the work
      double a = now();
      Song song;
      perform(song);
      double b = now();
      Mixer mix(s, R);
      Wave L, Rr;
      mix.render(song, L, Rr);
      double c = now();
      writeWav(A["song"], L, Rr);
      fprintf(stderr, "music %.1f s, rooms and convolution %.1f s, length %.1f s\n", b - a, c - b,
              L.size() / (double)SR);
      for (auto& m : mix.log) fprintf(stderr, "  %s\n", m.c_str());
      listen(L, Rr);
      return 0;
    }
    if (A.count("check"))
      return check(R, MTLCreateSystemDefaultDevice(), [dir stringByAppendingPathComponent:@"keystone.metallib"], s,
                   canFall ? &fall : nullptr);
    if (A.count("hall")) {
      // the live sound of the app, calculated without playing it: how loud is it before and after the limiter?
      struct P {
        const char* n;
        f3 eye, look;
        float fall = -1000;
      };
      static const P place[] = {
          {"nave", v3(-55, 1.7f, 1.6f), v3(1, 0, 0)},          {"organ loft", v3(-45, 20.5f, -3.4f), v3(-1, 0, 0)},
          {"choir", v3(8, 1.7f, 1.6f), v3(1, 0, 0)},           {"west front", v3(-131, 1.8f, 30), v3(1, 0, 0)},
          {"nave, open", v3(-55, 1.7f, 1.6f), v3(1, 0, 0), 9}, {"street, open", v3(-11.5f, 1.8f, 62), v3(0, 0, -1), 9}};
      const int N = canFall ? 6 : 4;
      Wave dry[5];
      {
        dry[4] = readMono(@"build/data/work.m4a");
        const char* file[] = {"organ", "choir-north", "choir-south"};
        for (int k = 0; k < 3; k++) dry[k] = readMono([NSString stringWithFormat:@"build/data/%s.m4a", file[k]]);
        dry[3] = readMono(@"build/data/stones.m4a");
      }
      std::vector<Echo> E;
      for (int i = 0; i < N; i++) {
        const P& p = place[i];
        if (p.fall > -900) {
          Moment m;
          m.xray = 1;
          m.fall = p.fall;
          id<MTLCommandBuffer> cb = [R.queue commandBuffer];
          present(R, s, &fall, cb, m, m);
          [cb commit];
        }
        for (int k = 0; k < Hall::SOURCES; k++) E.push_back(R.hear(SRC[k], FACE[k], NARROW[k], p.eye, p.look, 16384));
      }
      struct Out {
        std::string text;
        Wave l, r;
      };
      std::vector<Out> out(N * 2);
      Out* o = out.data();
      const Echo* e = E.data();
      const Wave* d = dry;
      dispatch_apply(N * 2, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t j) {
        const P& p = place[j / 2];
        const float lift = fabsf(p.eye.x) > 70 || fabsf(p.eye.z) > 20 ? LIFT : 1, u = j & 1 ? 1 : .001f, q = u * lift;
        auto h = std::make_unique<Hall>();
        h->part(Hall::ORGAN, d[0]);
        h->part(Hall::CHOIR_N, d[1]);
        h->part(Hall::CHOIR_S, d[2]);
        h->part(Hall::STONES, d[3]);
        h->part(Hall::WORK, d[4]);
        for (int k = 0; k < Hall::SOURCES; k++)
          h->room((Hall::Source)k, makeImpulse(e[j / 2 * Hall::SOURCES + k], k + 1));
        h->levelPipes(LOUD_PIPES * q);
        auto part = [&](const char* what, float secs, auto each) {
          Wave l((size_t)(secs * SR)), r(l.size());
          for (size_t i = 0; i < l.size(); i += 480) {
            each(i / (float)SR);
            h->run(&l[i], &r[i], 480);
          }
          float pk = 0;
          double s = 0;
          for (size_t i = SR / 2; i < l.size(); i++) {
            pk = std::max({pk, fabsf(l[i]), fabsf(r[i])});
            s += (l[i] * l[i] + r[i] * r[i]) / 2;
          }
          char b[160];
          snprintf(b, sizeof b, "%-11s %-24s %s  rms %6.1f dB  peak %6.1f dB\n", p.n, what, j & 1 ? "heard " : "before",
                   10 * log10(s / (l.size() - SR / 2) / u / u + 1e-12), 20 * log10(pk / u + 1e-9));
          o[j].text += b;
          o[j].l.insert(o[j].l.end(), l.begin(), l.end());
          o[j].r.insert(o[j].r.end(), r.begin(), r.end());
        };
        if (p.fall < -900) {
          h->seek(126);
          part("organ and choir, night", 10, [&](float) {
            h->level(Hall::ORGAN, LOUD_ORGAN * q);
            h->level(Hall::CHOIR_N, LOUD_CHOIR * q);
            h->level(Hall::CHOIR_S, LOUD_CHOIR * q);
          });
          for (int k = 0; k < 3; k++) h->level((Hall::Source)k, 0);
          part("the tail", 5, [](float) {});
          h->draw(1 << BOURDON8);
          part("one key, one stop", 4, [&](float t) { h->key(60, t < 3); });
          h->draw(1 << BOURDON16 | 1 << BOURDON8 | 1 << PRINCIPAL8 | 1 << OCTAVE4);
          part("four keys, first stops", 6, [&](float t) {
            for (int m : {48, 60, 64, 67}) h->key(m, t < 4);
          });
          h->draw((1 << STOPS) - 1);
          part("four keys, all stops", 6, [&](float t) {
            for (int m : {48, 60, 64, 67}) h->key(m, t < 4);
          });
          h->draw(0);
          h->silence();
          h->level(Hall::WORK, LOUD_WORK * q);
          part("the builders", 5, [](float) {});
          h->level(Hall::WORK, 0);
          part("the tail", 4, [](float) {});
        }
        h->level(Hall::STONES, LOUD_STONES * q);
        part("the fall", 14, [&](float t) { h->fallAt(t, 1); });
        h->level(Hall::STONES, 0);
        h->fallAt(0, 0);
        part("the tail", 4, [](float) {});
      });
      for (int k = 0; k < N; k++) { fprintf(stderr, "%s%s\n", out[k * 2].text.c_str(), out[k * 2 + 1].text.c_str()); }
      return writeWav(A["hall"], out[1].l, out[1].r) ? 0 : 1;
    }
    if (A.count("laid")) {  // how many stones are laid at every step of the work, for the page
      std::vector<float> at;
      for (auto& q : s.stones) {
        int g = s.group[q.zone];
        if (g == 0 || g == 2 || g == 3) at.push_back(q.t);
      }
      std::sort(at.begin(), at.end());
      const int n = (int)num("laid", 100);
      for (int i = 0; i <= n; i++)
        printf("%s%zu", i ? "," : "[", std::upper_bound(at.begin(), at.end(), i / (float)n) - at.begin());
      printf("]\n");
      return 0;
    }
    if (A.count("samples")) {
      // the same four bars of music without a building and at four places in this one, and the echo of the organ at
      // each place
      struct P {
        const char* n;
        f3 eye, look;
        float lift;
      };
      static const P place[] = {{"dry", v3(0, 0, 0), v3(1, 0, 0), 1},
                                {"nave", v3(-50, 1.7f, 1.6f), v3(1, 0, 0), 1},
                                {"choir", v3(9, 1.7f, 1.6f), v3(1, 0, 0), 1.5f},
                                {"vault", v3(-14, 29, 0), v3(1, 0, 0), 1},
                                {"street", v3(-11.5f, 1.8f, 62), v3(0, 0, -1), LIFT}};
      const double from = num("from", 37 * BAR), secs = 4 * BAR, tail = 9;
      std::string rooms;
      Wave dry[3];
      const char* file[] = {"organ", "choir-north", "choir-south"};
      for (int k = 0; k < 3; k++) dry[k] = readMono([NSString stringWithFormat:@"build/data/%s.m4a", file[k]]);
      for (const P& p : place) {
        auto h = std::make_unique<Hall>();
        for (int k = 0; k < 3; k++) {
          h->part((Hall::Source)k, dry[k]);
          Impulse i;
          if (p.n[0] == 'd') {
            i.l.assign(4800, 0);
            i.l[0] = k ? .05f : .14f;
            i.r = i.l;
          } else i = makeImpulse(R.hear(SRC[k], FACE[k], NARROW[k], p.eye, p.look, 65536), k + 1);
          h->room((Hall::Source)k, i);
          fprintf(stderr, "%s %d: echo %.2f s\n", p.n, k, i.t60);
          if (k == 0 && p.n[0] != 'd') {
            // every echo fills the range of its file; the gain that gives the true loudness goes beside it
            float pk = 0;
            for (const Wave& w : {i.l, i.r})
              for (float v : w) pk = std::max(pk, fabsf(v));
            for (Wave* w : {&i.l, &i.r})
              for (float& v : *w) v *= .9f / pk;
            if (!writeWav(A["samples"] + "/" + p.n + "-room.wav", i.l, i.r)) return 1;
            char b[96];
            snprintf(b, sizeof b, "%s\"%s\":{\"gain\":%.6f,\"echo\":%.1f}", rooms.empty() ? "" : ",", p.n,
                     pk / .9f * p.lift * LOUD_PIPES, i.t60);
            rooms += b;
          }
        }
        Wave l((size_t)((secs + tail) * SR)), r(l.size());
        h->seek(from);
        for (size_t i = 0; i < l.size(); i += 480) {
          const bool on = i < secs * SR;
          h->level(Hall::ORGAN, on ? LOUD_ORGAN * p.lift : 0);
          h->level(Hall::CHOIR_N, on ? LOUD_CHOIR * p.lift : 0);
          h->level(Hall::CHOIR_S, on ? LOUD_CHOIR * p.lift : 0);
          h->run(&l[i], &r[i], 480);
        }
        // a ring: the echo of the end runs into the beginning. A quarter of a second more lets a player choose its
        // joint freely
        const size_t N = (size_t)llround(secs * SR), more = SR / 4;
        for (Wave* w : {&l, &r}) {
          for (size_t i = N; i < w->size(); i++) (*w)[i - N] += (*w)[i];
          for (size_t i = 0; i < more; i++) (*w)[N + i] = (*w)[i];
          w->resize(N + more);
        }
        if (!writeWav(A["samples"] + "/" + p.n + ".wav", l, r)) return 1;
      }
      FILE* f = fopen((A["samples"] + "/rooms.json").c_str(), "w");
      if (!f) return 1;
      fprintf(f, "{%s}\n", rooms.c_str());
      fclose(f);
      return 0;
    }
    if (A.count("noise")) {
      // the sound of the second film: the recorded knocks at the speed of the picture, heard from the camera, and a few
      // keys of the organ
      const Film& F = theFall();
      if (!canFall) return 1;
      auto h = std::make_unique<Hall>();
      h->part(Hall::STONES, readMono(@"build/data/stones.m4a"));
      h->part(Hall::ORGAN, Wave(SR, 0.f));
      h->levelPipes(LOUD_PIPES * .8f);
      h->level(Hall::STONES, LOUD_STONES);
      struct Key {
        float on, off;
        int midi;
      };
      static const Key keys[] = {{.6f, 12.4f, 38},   {.6f, 12.4f, 45},   {3.4f, 12.4f, 50},  {6.0f, 12.4f, 53},
                                 {9.2f, 12.4f, 58},  {26.4f, 31.6f, 50}, {26.9f, 31.6f, 57}, {27.4f, 31.6f, 62},
                                 {27.9f, 31.6f, 66}, {28.6f, 31.6f, 69}, {29.4f, 31.6f, 74}};
      const size_t N = (size_t)(F.length * SR);
      const int B = 512;
      Wave l(N + B), r(N + B);
      int shot = -1;
      double next = 0;
      for (size_t i = 0; i < N; i += B) {
        double t = i / (double)SR;
        Moment m = F.at(t);
        if (m.shot != shot || t >= next) {
          Moment q = m;
          q.xray = 1;
          id<MTLCommandBuffer> cb = [R.queue commandBuffer];
          present(R, s, &fall, cb, q, q);
          [cb commit];
          for (int k : {(int)Hall::ORGAN, (int)Hall::STONES})
            h->room((Hall::Source)k,
                    makeImpulse(R.hear(SRC[k], FACE[k], NARROW[k], m.view.eye, norm(m.view.at - m.view.eye), 16384),
                                k + 1));
          shot = m.shot;
          next = t + .7;
        }
        h->draw(t < 20 ? 1 << BOURDON16 | 1 << BOURDON8 | 1 << GAMBA8
                       : 1 << BOURDON8 | 1 << FLUTE4 | 1 << CELESTE8 | 1 << GAMBA8);
        for (int k = Hall::LOW; k <= Hall::HIGH; k++) {
          bool d = false;
          for (const Key& q : keys) d |= q.midi == k && t >= q.on && t < q.off;
          h->key(k, d);
        }
        Moment b = F.at(t + .02);
        h->fallAt(m.fall, b.shot == m.shot ? std::max(0.f, (b.fall - m.fall) / .02f) : 0);
        h->run(&l[i], &r[i], B);
      }
      for (size_t i = 0; i < N; i++) {
        float g = (float)std::min(1.0, (N - i) / (1.5 * SR));
        l[i] *= g;
        r[i] *= g;
      }
      l.resize(N);
      r.resize(N);
      return writeWav(A["noise"], l, r) ? 0 : 1;
    }
    if (A.count("knocks")) {  // the dry sound of the recorded fall: every knock and crack
      Record rec;
      if (!rec.load("build/data/fall.rec")) return 1;
      Wave w = noiseOfFall(rec);
      return writeWav(A["knocks"], w, w) ? 0 : 1;
    }
    if (A.count("stems")) {  // the dry voices for the app, which plays them into the room live
      Song song;
      perform(song);
      std::string d = A["stems"] + "/";
      auto put = [&](const char* n, const Wave& w) { return writeWav(d + n + ".wav", w, w); };
      bool ok = put("organ", song.organ) && put("choir-north", song.choirN) && put("choir-south", song.choirS) &&
                put("work", song.work) && put("air-left", song.airL) && put("air-right", song.airR);
      return ok ? 0 : 1;
    }
    if (A.count("times")) {  // laying time by height for each part, and its outer bounds
      for (int g : {0, 2, 3})
        for (int y = 0; y < 100; y += 6) {
          float a = 9, c = 0, zz = 0, x0 = 1e9, x1 = -1e9;
          int n = 0;
          for (auto& q : s.stones)
            if (s.group[q.zone] == g && q.mid().y >= y && q.mid().y < y + 6) {
              a = std::min(a, q.t);
              c = std::max(c, q.t);
              n++;
              zz = std::max(zz, q.hi.z);
              x0 = std::min(x0, q.lo.x);
              x1 = std::max(x1, q.hi.x);
            }
          if (n) printf("group %d y %2d: t %.3f..%.3f  n %6d  z<%.1f x %.1f..%.1f\n", g, y, a, c, n, zz, x0, x1);
        }
      for (int z = 0; z < 7; z++) {
        float a = 9, c = 0, zz = 0;
        for (auto& q : s.stones)
          if (q.zone == z * 2 + 1) {
            a = std::min(a, q.t);
            c = std::max(c, q.t);
            zz = std::max(zz, q.hi.z);
          }
        printf("bay %d t %.3f..%.3f z<%.2f\n", z, a, c, zz);
      }
      return 0;
    }
    // --shots "name|eye|at|key=value key=value; ..." renders several views in one run
    std::vector<std::map<std::string, std::string>> S;
    if (A.count("shots")) {
      std::stringstream ss(A["shots"]);
      std::string one;
      while (std::getline(ss, one, ';')) {
        std::map<std::string, std::string> m = A;
        std::stringstream f(one);
        std::string part;
        int k = 0;
        while (std::getline(f, part, '|')) {
          size_t a = part.find_first_not_of(" \n"), b = part.find_last_not_of(" \n");
          if (a == std::string::npos) {
            k++;
            continue;
          }
          part = part.substr(a, b - a + 1);
          if (k == 0) m["o"] = "out/" + part + ".png";
          else if (k == 1) m["eye"] = part;
          else if (k == 2) m["at"] = part;
          else {
            std::stringstream kv(part);
            std::string e;
            while (kv >> e) {
              size_t q = e.find('=');
              if (q != std::string::npos) m[e.substr(0, q)] = e.substr(q + 1);
            }
          }
          k++;
        }
        if (k > 2) S.push_back(m);
      }
    } else S.push_back(A);
    for (auto& one : S) {
      @autoreleasepool {
        A = one;
        int w = (int)num("w", 1280), h = (int)num("h", 720), spp = (int)num("spp", 64);
        bool live = num("live", 0) > 0;
        float up = num("up", 1);
        View v;
        v.eye = vec("eye", v3(-55, 1.7f, 0));
        v.at = vec("at", v3(0, 14, 0));
        v.fov = num("fov", 65);
        v.lens = num("lens", 0);
        v.focus = num("focus", 10);
        Weather W;
        W.hour = num("hour", 10);
        W.day = num("day", 172);
        W.cloud = num("cloud", .3f);
        W.candles = num("candles", 0);
        W.haze = num("haze", .15f);
        W.wet = num("wet", 0);
        W.storm = num("storm", 0);
        W.cloudTime = num("ctime", 0);
        W.season = num("season", 0);
        W.snow = num("snow", 0);
        R.xray = num("xray", 0);
        float T = num("t", 2), rate = num("rate", 0), flight = num("flight", .02f);
        R.stand = Stand();
        R.partFree = false;
        if (T < 1.5f) standAt(s, *R.order, T, flight, T, flight, R.stand);
        if (A.count("open")) {
          const Open q = {num("open", 22), num("clock", 0)};
          openAt(s, *R.order, q, q, num("coarse", 0) > 0, R.stand);
        }
        if (A.count("fall")) {
          float f = num("fall", 0);
          fall.show(R, f, f - 1 / 60.f, R.xray > 0);
          R.dusty = num("air", 0) > 0;
          if (R.dusty) {
            double a = now();
            fall.settle(R, f);
            fprintf(stderr, "air %.2f s\n", now() - a);
          }
        }
        R.exposureBias = num("ev", 0);
        R.neutral = num("neutral", .42f);
        R.lineFront = num("front", -100);
        R.lineGain = num("gain", 1);
        R.sliceX = num("slicex", 0);
        R.sliceW = num("slicew", 1e4f);
        R.sliceRest = num("rest", 1);
        R.resize((int)(w / up), (int)(h / up), w, h, live);
        R.words = num("title", 0);
        if (R.words > 0) layTitle(R);
        Quality q;
        q.accum = !live;
        q.spp = live ? spp : std::min(spp, 4);
        if (!live) {
          q.cacheRate = .5f;
          q.cacheN = 256;
        }
        R.resetLight();
        W.dust = num("dust", 1);
        // fill the stored light first
        if (!live) {
          Quality w = q;
          w.spp = 1;
          for (int i = 0; i < 12; i++) {
            id<MTLCommandBuffer> cb = [R.queue commandBuffer];
            R.encode(cb, v, W, w, 0, i == 0);
            [cb commit];
            [cb waitUntilCompleted];
          }
        }
        int frames = live ? (int)num("frames", 60) : std::max(1, spp / q.spp);
        double gpu = 0, best = 1e9;
        for (int i = 0; i < frames; i++) {
          if (rate > 0) {
            float a = T + rate * (i - frames + 1), b = a - rate;
            standAt(s, *R.order, a, flight, b, flight, R.stand);
          }
          id<MTLCommandBuffer> cb = [R.queue commandBuffer];
          R.encode(cb, v, W, q, i / 60.0f, i == 0);
          [cb commit];
          [cb waitUntilCompleted];
          double g = cb.GPUEndTime - cb.GPUStartTime;
          gpu += g;
          best = std::min(best, g);
        }
        if (num("profile", 0) > 0) {
          R.profile = true;
          for (int k = 0; k < 2; k++) {
            id<MTLCommandBuffer> cb = [R.queue commandBuffer];
            R.encode(cb, v, W, q, 1, false);
            [cb commit];
            [cb waitUntilCompleted];
          }
          usleep(20000);
          R.profile = false;
          for (auto& p : R.passes) fprintf(stderr, "  %-12s %7.2f ms\n", p.first.c_str(), p.second);
        }
        const std::string to = A.count("o") ? A["o"] : "out/shot.png";
        [NSFileManager.defaultManager createDirectoryAtPath:[@(to.c_str()) stringByDeletingLastPathComponent]
                                withIntermediateDirectories:YES
                                                 attributes:nil
                                                      error:nil];
        if (!R.savePNG(to)) {
          fprintf(stderr, "the picture could not be written\n");
          return 1;
        }
        fprintf(stderr,
                "%-28s %d frames, %.2f ms best, %.2f ms mean, exposure %.3g, sun %.2f, %zu stones moving, %.2f M "
                "triangles\n",
                A.count("o") ? A["o"].c_str() : "", frames, best * 1e3, gpu / frames * 1e3, R.exposure, R.sunSeen(),
                R.stand.movers.size(), R.moving / 1e6);
      }
    }
  }
}
