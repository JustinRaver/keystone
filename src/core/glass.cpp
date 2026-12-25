// Stained glass, painted in metres in the plane of each window. The saints are drawn from the carved figures.
#include "plan.h"
#include "rose.h"
#include <dispatch/dispatch.h>
#include <mutex>

// Light that passes each kind of glass (linear)
static const f3 BLUE = v3(.020f, .115f, .58f), AZURE = v3(.055f, .25f, .80f), PALE = v3(.30f, .52f, .86f),
                RUBY = v3(.56f, .010f, .022f), FLAME = v3(.78f, .060f, .030f), GREEN = v3(.030f, .30f, .085f),
                LEAF = v3(.20f, .50f, .10f), GOLD = v3(.92f, .56f, .060f), AMBER = v3(.84f, .31f, .035f),
                PURPLE = v3(.27f, .030f, .26f), MURREY = v3(.40f, .095f, .075f), WHITE = v3(.80f, .82f, .69f),
                FLESH = v3(.84f, .55f, .40f), BROWN = v3(.34f, .15f, .055f);

static float fract(float x) { return x - floorf(x); }
static f2 rot(f2 p, float a) {
  float c = cosf(a), s = sinf(a);
  return v2(c * p.x - s * p.y, s * p.x + c * p.y);
}
static uint32_t cellId(int a, int b, uint32_t s) {
  return hash32((uint32_t)a * 73856093u ^ (uint32_t)b * 19349663u ^ s * 83492791u);
}
static float h01(uint32_t h) { return (h & 0xffff) / 65535.0f; }
static float vnoise(f2 p, uint32_t s) {
  int x = (int)floorf(p.x), y = (int)floorf(p.y);
  float u = p.x - x, v = p.y - y;
  u = u * u * (3 - 2 * u);
  v = v * v * (3 - 2 * v);
  return mix(mix(h01(cellId(x, y, s)), h01(cellId(x + 1, y, s)), u),
             mix(h01(cellId(x, y + 1, s)), h01(cellId(x + 1, y + 1, s)), u), v);
}
static f3 tint(f3 c, uint32_t id) {  // every sheet was blown by hand: no two pieces are the same
  float a = h01(id), b = h01(id >> 16);
  c *= .72f + .56f * a;
  float l = simd_dot(c, v3(.3f, .6f, .1f));
  c = mix(c, v3(l, l, l), .10f * b);
  return simd_clamp(c * v3(1 + .10f * (b - .5f), 1, 1 - .10f * (b - .5f)), v3(.001f, .001f, .001f), v3(1, 1, 1));
}
static float sdBox(f2 p, f2 h) {
  float x = fabsf(p.x) - h.x, y = fabsf(p.y) - h.y;
  return simd_length(v2(std::max(x, 0.f), std::max(y, 0.f))) + std::min(std::max(x, y), 0.f);
}
static float sdSeg(f2 p, f2 a, f2 b) {
  f2 q = p - a, d = b - a;
  return simd_length(q - d * clampf(simd_dot(q, d) / simd_dot(d, d), 0, 1));
}
static float sdFoil(f2 p, float r, int n, float ph) {
  float sn = sinf(PI / n), rf = r * sn / (1 + sn) * 1.10f, df = r - rf, st = 2 * PI / n, a = atan2f(p.y, p.x) - ph;
  a -= st * roundf(a / st);
  float l = simd_length(p);
  f2 q = v2(l * cosf(a) - df, l * sinf(a));
  return std::min(simd_length(q) - rf, l - df * cosf(PI / n));
}
static float sdArch(f2 p, float hw, float ys, float rise) {
  Arc2 A(hw, ys, rise);
  if (p.y < ys) return fabsf(p.x) - hw;
  return simd_length(v2(fabsf(p.x) + A.cx, p.y - ys)) - A.R;
}
// base on y = 0
static float sdTri(f2 p, float hw, float h) {
  float x = fabsf(p.x), l = sqrtf(hw * hw + h * h);
  return std::max(-p.y, (x * h + (p.y - h) * hw) / l);
}
// almond along y
static float sdLeaf(f2 p, float len, float wd) {
  float R = (len * len + wd * wd) / (4 * wd);
  return simd_length(v2(fabsf(p.x) + R - wd / 2, p.y)) - R;
}

struct Ink {
  float px;
  f3 c = BLUE;
  float lead = 0, paint = 0, near = 1, shade = 1;
  float cov(float d) const { return clampf(.5f - d / px, 0, 1); }
  void clear() {
    lead = paint = 0;
    near = shade = 1;
  }
  void shape(float d, f3 col, float w = .009f) {
    float k = cov(d);
    if (k > .5f) near = 1;
    if (k > 0) {
      c = mix(c, col, k);
      lead *= 1 - k;
      paint *= 1 - k;
      shade = mix(shade, 1, k);
    }
    cut(fabsf(d), w);
  }
  // colour without its own lead: painted or flashed glass
  void soft(float d, f3 col) {
    float k = cov(d);
    c = mix(c, col, k);
  }
  void cut(float d, float w = .009f) {
    lead = std::max(lead, cov(d - w / 2));
    near = std::min(near, d);
  }
  void line(float d, float w = .006f, float k = 1) { paint = std::max(paint, cov(d - w / 2) * k); }
};

// ---------------------------------------------------------------- figures
struct FigMap {
  static const int W = 340, H = 1060;
  std::vector<uint8_t> part;
  std::vector<float> edge, shade;
};
static const float FX = .34f, FY0 = -.10f, FY1 = 2.02f;
static const FigMap& figMap(int kind) {
  static FigMap M[STATUES];
  static std::once_flag f[STATUES];
  int k = kind % STATUES;
  std::call_once(f[k], [=] {
    FigMap& m = M[k];
    const int W = FigMap::W, H = FigMap::H;
    const Mesh& g = statue(k, true);
    m.part.assign(W * H, 0);
    m.edge.assign(W * H, 9);
    m.shade.assign(W * H, 1);
    std::vector<float> z(W * H, -9);
    auto X = [&](f3 p) { return v2((p.x + FX) / (2 * FX) * W, (p.y - FY0) / (FY1 - FY0) * H); };
    for (size_t i = 0; i < g.i.size(); i += 3) {
      f3 P[3] = {g.p[g.i[i]], g.p[g.i[i + 1]], g.p[g.i[i + 2]]}, N[3] = {g.n[g.i[i]], g.n[g.i[i + 1]], g.n[g.i[i + 2]]};
      f2 a = X(P[0]), b = X(P[1]), c = X(P[2]);
      float ar = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
      if (fabsf(ar) < 1e-7f) continue;
      int x0 = std::max(0, (int)floorf(std::min({a.x, b.x, c.x}))),
          x1 = std::min(W - 1, (int)ceilf(std::max({a.x, b.x, c.x}))),
          y0 = std::max(0, (int)floorf(std::min({a.y, b.y, c.y}))),
          y1 = std::min(H - 1, (int)ceilf(std::max({a.y, b.y, c.y})));
      for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
          f2 q = v2(x + .5f, y + .5f);
          float u = ((b.x - q.x) * (c.y - q.y) - (b.y - q.y) * (c.x - q.x)) / ar,
                v = ((c.x - q.x) * (a.y - q.y) - (c.y - q.y) * (a.x - q.x)) / ar, w = 1 - u - v;
          if (u < -.01f || v < -.01f || w < -.01f) continue;
          f3 s = P[0] * u + P[1] * v + P[2] * w;
          int id = y * W + x;
          if (s.z <= z[id]) continue;
          z[id] = s.z;
          int pt = F_ROBE;
          figure(s, k, &pt);
          m.part[id] = (uint8_t)pt;
          f3 n = norm(N[0] * u + N[1] * v + N[2] * w);
          m.shade[id] = clampf(.62f + .42f * (n.z * .55f - n.x * .55f + n.y * .30f), .30f, 1.05f);
        }
    }
    // Distance to the nearest pixel of another piece, in figure units
    const float dx = 2 * FX / W, dy = (FY1 - FY0) / H, dd = sqrtf(dx * dx + dy * dy);
    auto& e = m.edge;
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++) {
        int i = y * W + x;
        if ((x + 1 < W && m.part[i] != m.part[i + 1]) || (y + 1 < H && m.part[i] != m.part[i + W]) ||
            (x && m.part[i] != m.part[i - 1]) || (y && m.part[i] != m.part[i - W]))
          e[i] = 0;
      }
    for (int pass = 0; pass < 2; pass++)
      for (int j = 0; j < H; j++)
        for (int q = 0; q < W; q++) {
          int y = pass ? H - 1 - j : j, x = pass ? W - 1 - q : q, i = y * W + x, s = pass ? 1 : -1;
          if (x + s >= 0 && x + s < W) e[i] = std::min(e[i], e[i + s] + dx);
          if (y + s >= 0 && y + s < H) {
            e[i] = std::min(e[i], e[i + s * W] + dy);
            for (int g2 = -1; g2 <= 1; g2 += 2)
              if (x + g2 >= 0 && x + g2 < W) e[i] = std::min(e[i], e[i + s * W + g2] + dd);
          }
        }
  });
  return M[k];
}
// foot: where the figure stands. H: height of a person. sx: width factor.
static void saint(Ink& I, f2 p, f2 foot, float H, float sx, int kind, uint32_t seed, float lw, bool halo = true) {
  float s = H / 1.8f;
  f2 q = (p - foot) / s;
  q.x /= sx;
  if (fabsf(q.x) > .42f || q.y < -.12f || q.y > 2.05f) return;
  kind %= STATUES;
  static const f3 ROBE[] = {WHITE, GREEN, AMBER, PURPLE, WHITE, LEAF, MURREY, GOLD},
                  MANT[] = {RUBY, GOLD, GREEN, RUBY, AZURE, MURREY, AZURE, PURPLE};
  uint32_t h = hash32(seed * 977 + kind);
  int cr = h % 8, cm = (h >> 4) % 8;
  if (cr == cm) cm = (cm + 3) % 8;
  float hy = kind == 1 || kind == 5 ? 1.70f : 1.665f;
  if (halo) {
    float d = (simd_length(v2(q.x * sx, q.y - hy)) - .205f) * s;
    I.shape(d, tint(h & 256 ? RUBY : GOLD, h >> 3), lw);
    I.shape(d + .035f * s, tint(h & 256 ? FLAME : AMBER, h >> 5), lw * .8f);
    float a = atan2f(q.x * sx, q.y - hy);
    if (d < 0) I.line(fabsf(sinf(a * 9)) * .1f * s, .010f * s, simd_length(v2(q.x * sx, q.y - hy)) > .165f ? .8f : 0);
  }
  const FigMap& M = figMap(kind);
  float fx = (q.x + FX) / (2 * FX) * FigMap::W - .5f, fy = (q.y - FY0) / (FY1 - FY0) * FigMap::H - .5f;
  int ix = (int)lroundf(fx), iy = (int)lroundf(fy);
  if (ix < 1 || iy < 1 || ix >= FigMap::W - 1 || iy >= FigMap::H - 1) return;
  int id = iy * FigMap::W + ix, part = M.part[id];
  auto bil = [&](const std::vector<float>& a) {
    int x = (int)floorf(fx), y = (int)floorf(fy);
    float u = fx - x, v = fy - y;
    int i = y * FigMap::W + x;
    return mix(mix(a[i], a[i + 1], u), mix(a[i + FigMap::W], a[i + FigMap::W + 1], u), v);
  };
  float e = bil(M.edge) * s;
  if (part == F_NONE) {
    I.cut(e, lw);
    return;
  }
  f3 col = WHITE;
  uint32_t piece = 0;
  float x = q.x, y = q.y;
  const float pw = std::max(.0055f, .0065f * s);
  float sh = mix(1, bil(M.shade), .75f);
  switch (part) {
    case F_ROBE: {
      col = ROBE[cr];
      int band = (int)floorf((y + .12f * sinf(x * 9 + cr)) / .52f);
      piece = band;
      I.clear();
      float g = fabsf(fract((y + .12f * sinf(x * 9 + cr)) / .52f + .5f) - .5f) * .52f * s;
      for (int k = -3; k <= 3; k++) {
        float lx = (.030f + .018f * (1.3f - y)) * k + .012f * sinf(y * 6 + k * 2.1f + kind), t = fabsf(x - lx);
        I.line(t * s, pw * (.6f + .6f * fract(k * .37f + y * 1.3f)), y < 1.36f ? .85f : 0);
      }
      if (y < .13f) {
        f3 hem = cr == 7 || cr == 2 ? RUBY : GOLD;
        col = hem;
        piece = 99;
        I.line(fabsf(y - .13f) * s, pw);
        I.line((fabsf(fract(x / .05f) - .5f) * .05f - .008f) * s, pw, .9f);
      }
      I.c = tint(col, h + piece * 77);
      if (y >= .13f) I.cut(g, lw);
      break;
    }
    case F_MANTLE: {
      float sg = kind & 1 ? 1 : -1, w = (y + sg * x * 1.1f + x * x * 6), band = floorf(w / .46f);
      piece = (uint32_t)(int)band * 2 + (x > 0);
      I.clear();
      I.c = tint(MANT[cm], h * 3 + piece * 131);
      float t = fabsf(fract(w / .105f) - .5f) * .105f / (1 + fabsf(sg * 1.1f + 12 * x) * .5f);
      float fade = clampf(.35f + .65f * sinf(x * 22 + band * 2 + y * 3), 0, 1);
      I.line(t * s, pw * (.5f + fade), .9f);
      I.cut(fabsf(fract(w / .46f + .5f) - .5f) * .46f / 1.3f * s, lw);
      I.soft((e / s - .020f) * s, I.c * 0 + tint(cm == 1 || cm == 7 ? RUBY : GOLD, h + 5));
      I.line(fabsf(e - .020f * s), pw * .8f);
      break;
    }
    case F_SLEEVE:
      I.clear();
      I.c = tint(ROBE[(cr + 3) % 8], h + 11);
      I.line(fabsf(fract((x * (x > 0 ? 1 : -1) + y * .7f) / .032f) - .5f) * .032f * s, pw * .8f, .8f);
      break;
    case F_SKIN: {
      I.clear();
      I.c = tint(FLESH, h & 0xff);
      sh = mix(1.12f, sh, .35f);
      f2 f = v2(x, y - 1.655f);
      if (fabsf(f.y) < .13f && fabsf(f.x) < .10f) {
        float ax = fabsf(f.x) - .031f;
        float eye = simd_length(v2(ax, (f.y - .013f) * 1.9f)) - .017f;
        I.line(fabsf(eye) * s, .0045f * s + .001f);
        I.line((simd_length(v2(ax, f.y - .013f)) - .004f) * s, .006f * s);
        I.line(fabsf(simd_length(v2(ax * .8f, f.y + .010f)) - .046f) * s, .0055f * s, f.y > .024f ? 1 : 0);
        I.line(sdSeg(v2(f.x, f.y), v2(-.012f, .030f), v2(-.014f, -.022f)) * s, .0045f * s);
        I.line(sdSeg(f, v2(-.014f, -.024f), v2(.010f, -.028f)) * s, .005f * s);
        I.line(sdSeg(f, v2(-.024f, -.050f), v2(.024f, -.050f)) * s, .0065f * s);
      }
      break;
    }
    case F_HAIR:
      I.clear();
      I.c = tint(h & 4096 ? BROWN : h & 8192 ? AMBER : WHITE, h >> 7);
      I.line(fabsf(fract((x + .010f * sinf(y * 60)) / .017f) - .5f) * .017f * s, pw * .7f, .9f);
      break;
    case F_CROWN:
      I.clear();
      I.c = tint(GOLD, h >> 9);
      I.line((simd_length(v2((fract(x / .045f) - .5f) * .045f, y - 1.735f)) - .007f) * s, pw);
      break;
    case F_VEIL:
      I.clear();
      I.c = tint(h & 1 ? WHITE : AZURE, h >> 11);
      I.line(fabsf(simd_length(v2(x, y - 1.64f)) - .125f) * s, pw, .8f);
      I.line(fabsf(simd_length(v2(x, y - 1.64f)) - .150f) * s, pw, .6f);
      break;
    case F_ATTR:
      I.clear();
      I.c = tint(kind == 2 || kind == 3 ? (h & 64 ? RUBY : WHITE) : kind == 4 ? WHITE : GOLD, h >> 13);
      break;
    case F_FOOT:
      I.clear();
      I.c = tint(LEAF, h >> 15);
      break;
    case F_HALO:
      I.clear();
      I.c = tint(GOLD, h >> 12);
      break;
  }
  I.shade = sh;
  I.cut(e, part == F_SKIN || part == F_HAIR || part == F_CROWN ? lw * .75f : lw);
}

// ---------------------------------------------------------------- grounds and borders
static void mosaic(Ink& I, f2 p, float s, int style, f3 a, f3 b, f3 c, uint32_t seed, float lw = .008f) {
  if (style == 0) {  // lozenges, small squares where the leads cross, a painted flower in each
    f2 q = v2(p.x * 1.18f + p.y * .84f, p.y * .84f - p.x * 1.18f) * (.72f / s);
    int i = (int)floorf(q.x), j = (int)floorf(q.y);
    f2 f = q - v2(i, j) - v2(.5f, .5f);
    I.c = tint(a, cellId(i, j, seed));
    I.clear();
    I.cut((.5f - std::max(fabsf(f.x), fabsf(f.y))) * s, lw);
    float d4 = sdFoil(f, .30f, 4, 0) * s;
    I.line(fabsf(d4), s * .035f, .85f);
    I.line((simd_length(f) - .07f) * s, s * .02f, .85f);
    int u = (int)lroundf(q.x), v = (int)lroundf(q.y);
    f2 g = v2(fabsf(q.x - u), fabsf(q.y - v));
    I.shape((std::max(g.x, g.y) - .19f) * s, tint((u + v) & 1 ? b : c, cellId(u, v, seed + 7)), lw);
  } else if (style == 1) {  // rings that overlap
    f2 q = p / s;
    int i = (int)lroundf(q.x), j = (int)lroundf(q.y);
    f2 f = q - v2(i, j);
    I.c = tint(b, cellId(i, j, seed));
    I.clear();
    I.cut((.5f - std::max(fabsf(f.x), fabsf(f.y))) * s, lw * .7f);
    I.shape((simd_length(f) - .43f) * s, tint(a, cellId(i, j, seed + 3)), lw);
    I.line(fabsf(simd_length(f) - .32f) * s, s * .03f, .9f);
    I.shape((sdFoil(f, .20f, 4, PI / 4)) * s, tint(c, cellId(i, j, seed + 5)), lw * .8f);
  } else {  // scales
    f2 q = v2(p.x / s, p.y / (s * .62f));
    f3 col = a;
    float dmin = 9;
    uint32_t id = 0;
    for (int r = 1; r >= -1; r--) {
      int j = (int)floorf(q.y) + r;
      float ox = j & 1 ? .5f : 0;
      int i = (int)floorf(q.x - ox);
      f2 g = v2(q.x - ox - i - .5f, (q.y - j) * .62f);
      float d = simd_length(g) - .56f;
      if (d < 0 && g.y > -.01f) {
        id = cellId(i, j, seed);
        col = (i + j * 3) % 3 == 0 ? b : (i + j) % 4 == 0 ? c : a;
        dmin = -d;
        I.clear();
        I.line(fabsf(d + .12f) * s, s * .035f, .8f);
        I.line(fabsf(g.x) * s, s * .03f, g.y < .3f ? .8f : 0);
        break;
      }
    }
    I.c = tint(col, id);
    I.shade = 1;
    I.cut(dmin * s, lw);
  }
}
// d: distance inwards from the edge. along: distance along the edge.
static bool border(Ink& I, float d, float along, float w, f3 a, f3 b, f3 leaf, uint32_t seed) {
  if (d > w) return false;
  I.clear();
  float t = d / w;
  const float lw = .008f;
  auto edge = [&](float x) { I.cut(fabsf(d - x * w), lw); };
  if (t < .15f) {
    int k = (int)floorf(along / .26f);
    I.c = tint(WHITE, cellId(k, 1, seed));
    I.cut(fabsf(fract(along / .26f + .5f) - .5f) * .26f, lw);
  } else if (t < .76f) {
    float L = w * 1.15f;
    int k = (int)floorf(along / L);
    float u = fract(along / L) - .5f;
    I.c = tint(k & 1 ? b : a, cellId(k, 2, seed));
    I.cut((.5f - fabsf(u)) * L, lw);
    f2 q = v2((t - .455f) * w, u * L);
    float r = w * .25f;
    if (k & 1) {
      I.shape(sdFoil(q, r, 4, 0), tint(leaf, cellId(k, 3, seed)), lw * .9f);
      I.shape(simd_length(q) - r * .30f, tint(RUBY, cellId(k, 4, seed)), lw * .7f);
    } else {
      float dl = std::min({sdLeaf(q - v2(0, .10f * w), w * .44f, w * .15f),
                           sdLeaf(rot(q, .95f) - v2(0, .12f * w), w * .34f, w * .13f),
                           sdLeaf(rot(q, -.95f) - v2(0, .12f * w), w * .34f, w * .13f)});
      I.shape(dl, tint(WHITE, cellId(k, 5, seed)), lw * .9f);
      I.line(fabsf(q.x), .004f, q.y > -.1f * w && dl < 0 ? 1 : 0);
    }
  } else if (t < .87f) {
    int k = (int)floorf(along / .34f);
    I.c = tint(RUBY, cellId(k, 6, seed));
    I.cut(fabsf(fract(along / .34f + .5f) - .5f) * .34f, lw);
  } else {
    float L = w * .13f;
    float u = (fract(along / L) - .5f) * L;
    int k = (int)floorf(along / .5f);
    I.c = tint(WHITE, cellId(k, 7, seed));
    float r = simd_length(v2(u, d - .935f * w));
    I.paint = std::max(I.paint, 1 - I.cov(r - L * .40f));
  }
  edge(.15f);
  edge(.76f);
  edge(.87f);
  edge(1);
  return true;
}
static void vine(Ink& I, f2 p, float s, f3 stem, f3 leaf, uint32_t seed) {  // foliage scroll that climbs the light
  float k = p.y / s, w = .30f * s;
  float x0 = sinf(k * PI) * w, dx = cosf(k * PI) * PI * w / s;
  float d = fabsf(p.x - x0) / sqrtf(1 + dx * dx);
  for (int j = -1; j <= 1; j++) {
    int n = (int)floorf(k) + j;
    float sg = n & 1 ? -1 : 1;
    f2 c = v2(-sg * w * .10f, (n + .5f) * s);
    f2 q = p - c;
    float r = simd_length(q), a = atan2f(q.y, q.x * sg);
    float spiral = s * .40f * (1 - (a + PI) / (2 * PI) * .55f);
    d = std::min(d, fabsf(r - spiral) + (r > s * .42f ? 9 : 0));
    f2 u = v2(q.x * sg - s * .02f, q.y);
    float f = sdFoil(u, s * .17f, 5, .3f);
    I.shape(f, tint((n & 1) ? leaf : GOLD, cellId(n, 3, seed)), .008f);
    I.shape(simd_length(u) - s * .045f, tint(RUBY, cellId(n, 4, seed)), .007f);
    I.line(fabsf(f + s * .03f), .005f, .8f);
  }
  I.shape(d - s * .030f, tint(stem, seed), .007f);
}

static void canopy(Ink& I, f2 p, float y0, float y1, float hw, uint32_t seed) {
  // gilded shrine: columns, trefoil arch, gable, turrets
  float cw = hw * .16f, xs = fabsf(p.x);
  float col = sdBox(v2(xs - hw + cw / 2, p.y - (y0 + y1) / 2), v2(cw / 2, (y1 - y0) / 2));
  int seg = (int)floorf((p.y - y0) / .42f);
  I.shape(col, tint(seg & 1 ? GOLD : WHITE, cellId(seg, p.x > 0, seed)), .008f);
  if (col < 0) {
    I.cut(fabsf(fract((p.y - y0) / .42f + .5f) - .5f) * .42f);
    I.line(fabsf(fabsf(xs - hw + cw / 2) - cw * .2f), .005f, .8f);
  }
  I.shape(sdBox(v2(xs - hw + cw / 2, p.y - y1 + .04f), v2(cw * .72f, .055f)), tint(GOLD, seed + 1), .008f);
  // Turrets stand behind the gable
  float gh = hw * 1.25f, by = y1 + .02f;
  for (int k = 0; k < 2; k++) {
    float tx = k ? hw * .38f : hw * .80f, tw = k ? hw * .13f : hw * .17f, th = k ? gh * 1.05f : gh * .62f;
    float t = sdBox(v2(xs - tx, p.y - by - th / 2), v2(tw, th / 2));
    I.shape(t, tint(k ? WHITE : PALE, cellId(k, p.x > 0, seed + 2)), .008f);
    if (t < 0) {
      I.line((sdArch(v2(xs - tx, p.y), tw * .42f, by + th * .72f, tw * .6f)), .006f, p.y > by + th * .35f ? 1 : 0);
    }
    I.shape(sdTri(v2(xs - tx, p.y - by - th), tw * 1.25f, tw * 2.7f), tint(k ? RUBY : GREEN, cellId(k, 9, seed)),
            .008f);
  }
  float gb = sdTri(v2(p.x, p.y - by), hw * .98f, gh);
  I.shape(gb, tint(GOLD, seed + 3), .009f);
  I.shape(gb + hw * .10f, tint(RUBY, seed + 4), .008f);
  I.shape(sdFoil(v2(p.x, p.y - by - gh * .38f), hw * .19f, 4, 0), tint(WHITE, seed + 5), .008f);
  I.shape(simd_length(v2(p.x, p.y - by - gh * .38f)) - hw * .07f, tint(AZURE, seed + 6), .007f);
}

static void scene(Ink& I, f2 p, float r, uint32_t seed) {
  // a small story: people, a town gate or a tree, a strip of ground
  uint32_t h = hash32(seed * 31337 + 5);
  f3 sky = h & 1 ? BLUE : AZURE;
  {
    float w = p.y + .15f * r * sinf(p.x / r * 3 + (h & 7));
    int k = (int)floorf(w / (r * .42f)), j = (int)floorf((p.x + .3f * r * h01(cellId(k, 2, h))) / (r * .55f));
    I.c = tint(sky, cellId(k, j, h));
    I.clear();
    I.cut(fabsf(fract(w / (r * .42f) + .5f) - .5f) * r * .42f, .008f);
  }
  float gy = -.62f * r;
  int side = h & 2 ? 1 : -1;
  f2 b = v2(p.x * side, p.y - gy);
  if (h & 4) {
    f2 t = b - v2(-.62f * r, 0);
    I.shape(sdBox(t - v2(0, .50f * r), v2(.16f * r, .50f * r)), tint(WHITE, h >> 3), .008f);
    I.shape(sdTri(t - v2(0, 1.0f * r), .22f * r, .36f * r), tint(RUBY, h >> 4), .008f);
    I.shape(sdArch(t, .08f * r, .30f * r, .12f * r) + (t.y < 0 ? 9 : 0), tint(MURREY, h >> 5), .007f);
    I.line(sdBox(t - v2(0, .78f * r), v2(.03f * r, .07f * r)), .004f);
    I.shape(sdBox(t - v2(.02f * r, .66f * r), v2(.21f * r, .025f * r)), tint(GOLD, h >> 6), .007f);
  } else {
    f2 t = b - v2(-.60f * r, 0);
    I.shape(sdSeg(t, v2(0, 0), v2(.05f * r, .75f * r)) - .035f * r, tint(BROWN, h >> 3), .007f);
    for (int k = 0; k < 3; k++) {
      f2 c = v2((k - 1) * .17f * r, (.82f + (k == 1) * .20f) * r);
      I.shape(sdFoil(t - c, .19f * r, 5, .4f * k), tint(k == 1 ? LEAF : GREEN, cellId(k, 4, h)), .007f);
    }
  }
  I.shape(p.y - gy - .03f * r * sinf(p.x / r * 7 + (h & 15)), tint(h & 8 ? LEAF : GOLD, h >> 7), .008f);
  int n = 2 + ((h >> 5) & 1);
  for (int k = 0; k < n; k++) {
    float x = side * r * (n == 2 ? (k ? .50f : -.02f) : (-.18f + k * .42f));
    f2 q = p;
    bool flip = ((h >> (9 + k)) & 1);
    if (flip) q.x = 2 * x - q.x;
    saint(I, q, v2(x, gy + .01f), r * (1.24f + .10f * h01(h >> k)), 1.15f, (h >> (11 + 3 * k)) % 8, h + k * 13, .007f,
          k == 0 || (h >> 20 & 1));
  }
  if (h & 16) {
    f2 s = p - v2(side * -.15f * r, .70f * r);
    I.shape(sdFoil(s, .12f * r, 6, 0), tint(GOLD, h), .007f);
  }
}
static void medallion(Ink& I, f2 p, float r, int shape, uint32_t seed) {
  float d = shape == 0   ? simd_length(p) - r
            : shape == 1 ? sdFoil(p, r * 1.10f, 4, PI / 4)
                         : (fabsf(p.x) + fabsf(p.y) * .92f) * .72f - r * .86f;
  if (d > .02f) return;
  I.shape(d, tint(RUBY, seed), .010f);
  float a = atan2f(p.y, p.x);
  I.cut(fabsf(sinf(a * 6)) * r * .16f + (d < -.055f ? 9 : 0), .008f);
  I.shape(d + .050f, tint(WHITE, seed + 1), .008f);
  float k = a * r / .036f;
  float u = (fract(k) - .5f) * .036f, dr = d + .072f;
  if (d < -.05f && d > -.094f) I.paint = std::max(I.paint, 1 - I.cov(simd_length(v2(u, dr)) - .014f));
  if (d + .094f < .01f) {
    Ink J = I;
    scene(J, p, r * .92f, seed);
    float m = I.cov(d + .094f);
    I.c = mix(I.c, J.c, m);
    I.lead = mix(I.lead, J.lead, m);
    I.paint = mix(I.paint, J.paint, m);
    I.shade = mix(I.shade, J.shade, m);
    if (m > .5f) I.near = J.near;
    I.cut(fabsf(d + .094f), .009f);
  }
}
static void rosette(Ink& I, f2 p, float r, int n, f3 a, f3 b, uint32_t seed) {
  I.shape(simd_length(p) - r, tint(a, seed), .009f);
  float an = atan2f(p.y, p.x);
  I.cut(fabsf(sinf(an * n / 2)) * simd_length(p) * 2 / n + (simd_length(p) > r ? 9 : 0), .008f);
  I.shape(sdFoil(p, r * .74f, n, 0), tint(b, cellId((int)floorf((an + PI) / (2 * PI) * n + .5f) % n, 1, seed)), .009f);
  I.line(fabsf(sdFoil(p, r * .60f, n, 0)), .008f, .8f);
  I.shape(simd_length(p) - r * .27f, tint(GOLD, seed + 2), .009f);
  I.line(fabsf(simd_length(p) - r * .18f), .007f, .9f);
  I.shape(simd_length(p) - r * .10f, tint(RUBY, seed + 3), .007f);
}

// ---------------------------------------------------------------- windows
struct Eye {
  f2 c;
  float r;
  int foils;
};
struct Light {
  float u;
  Arc2 A;
};
static void layout(float u, const Arc2& A, int depth, int level, std::vector<Light>& L, std::vector<Eye>& E) {
  // same numbers as tracery()
  if (!depth) {
    L.push_back({u, A});
    return;
  }
  float bw = level == 0 ? .22f : .15f, s = (A.s - bw / 2) / 2, uc = (A.s + bw / 2) / 2,
        drop = A.h * (level == 0 ? .06f : .10f);
  Arc2 S(s, A.y0 - drop, s * A.h / A.s);
  for (int e = -1; e <= 1; e += 2) layout(u + e * uc, S, depth - 1, level + 1, L, E);
  float lo = S.y0, hi = A.y0 + A.h;
  auto rad = [&](float v) { return A.R - sqrtf(A.cx * A.cx + (v - A.y0) * (v - A.y0)); };
  for (int i = 0; i < 40; i++) {
    float v = (lo + hi) / 2, d2 = sqrtf((uc + S.cx) * (uc + S.cx) + (v - S.y0) * (v - S.y0)) - S.R - bw / 2;
    if (rad(v) > d2) lo = v;
    else hi = v;
  }
  E.push_back({v2(u, lo), rad(lo) - bw / 2, level == 0 ? 8 : 4});
}
struct Win {
  float hw, sill, ys, rise;
  int depth;
  float w, h;
  std::vector<Light> L;
  std::vector<Eye> E;
};
static Win makeWin(float hw, float sill, float ys, float rise, int depth) {
  Win W{hw, sill, ys, rise, depth, 2 * hw, ys + rise - sill, {}, {}};
  layout(0, Arc2(hw, ys, rise), depth, depth == 1 && hw < 1.2f ? 1 : 0, W.L, W.E);
  return W;
}

static void heads(Ink& I, f2 p, const Win& W, uint32_t seed, f3 a, f3 b) {
  for (size_t k = 0; k < W.E.size(); k++) {
    const Eye& e = W.E[k];
    float d = simd_length(p - e.c) - e.r - .03f;
    if (d < 0) {
      f2 q = p - e.c;
      uint32_t s = seed + (uint32_t)k * 17;
      if (e.r > .55f) {  // petals round a small picture
        mosaic(I, q, .17f, 1, BLUE, RUBY, GOLD, s);
        float an = atan2f(q.y, q.x), st = 2 * PI / e.foils;
        int j = (int)lroundf((an - PI / 8) / st);
        float aa = PI / 8 + j * st;
        f2 c = v2(cosf(aa), sinf(aa)) * e.r * .70f;
        I.shape(simd_length(q - c) - e.r * .235f, tint(j & 1 ? RUBY : AZURE, cellId(j, 2, s)), .010f);
        f2 g = rot(q - c, -aa);
        I.shape(sdFoil(g, e.r * .16f, 5, 0), tint(j & 1 ? GOLD : WHITE, cellId(j, 3, s)), .009f);
        I.shape(simd_length(g) - e.r * .05f, tint(j & 1 ? AZURE : RUBY, cellId(j, 4, s)), .008f);
        medallion(I, q, e.r * .43f, 0, s);
      } else rosette(I, q, e.r + .03f, e.foils > 4 ? 8 : 4, a, b, s);
      return;
    }
  }
  mosaic(I, p, .15f, 0, a, b, GOLD, seed + 3);
}
static void paintWin(Ink& I, f2 p, const Win& W, int slot) {
  // p: from the middle of the sill line, y is the real height
  uint32_t seed = 1000 + slot * 97;
  const Light* L = nullptr;
  int li = 0;
  for (size_t i = 0; i < W.L.size(); i++)
    if (fabsf(p.x - W.L[i].u) < W.L[i].A.s + .04f) {
      L = &W.L[i];
      li = (int)i;
      break;
    }
  bool in = L && sdArch(v2(p.x - L->u, p.y), L->A.s + .02f, L->A.y0, L->A.h) < 0;
  bool warm = (slot & 1);
  f3 gA = warm ? RUBY : BLUE, gB = warm ? BLUE : RUBY;
  if (!in) {
    heads(I, p, W, seed, warm ? AZURE : RUBY, warm ? RUBY : AZURE);
    return;
  }
  f2 q = v2(p.x - L->u, p.y);
  float hw = L->A.s, y = p.y - W.sill, dEdge = -sdArch(q, hw, L->A.y0, L->A.h);
  uint32_t s = seed + li * 41;
  float along = p.y < L->A.y0 ? y : (L->A.y0 - W.sill) + atan2f(p.y - L->A.y0, fabsf(q.x) + L->A.cx) * L->A.R;
  if (q.x < 0) along += .11f;
  if (slot >= G_TOWER && slot < G_ROSE_T) {  // pale windows: painted scrolls, coloured straps
    f2 k = v2(q.x / .30f, y / .42f);
    int i = (int)floorf(k.x + k.y), j = (int)floorf(k.y - k.x);
    f2 f = v2(fract(k.x + k.y) - .5f, fract(k.y - k.x) - .5f);
    I.c = tint(mix(WHITE, PALE, .25f), cellId(i, j, s));
    I.cut((.5f - std::max(fabsf(f.x), fabsf(f.y))) * .24f);
    float a = atan2f(f.y, f.x), r = simd_length(f);
    I.line(fabsf(r - .24f - .06f * cosf(a * 4)) * .3f, .007f, .7f);
    I.line(fabsf(r - .10f) * .3f, .006f, .7f);
    if ((i + j) % 4 == 0) I.shape((r - .13f) * .3f, tint(i & 1 ? RUBY : AZURE, cellId(i, j, s + 1)));
    float st = fabsf(fabsf(fract(y / 1.5f) - .5f) * 1.5f - fabsf(q.x) * 1.3f) * .6f;
    I.shape(st - .030f, tint((int)floorf(y / .37f) & 1 ? BLUE : RUBY, cellId((int)floorf(y / .37f), 6, s)), .008f);
    border(I, dEdge, along, .17f, BLUE, RUBY, GOLD, s);
    return;
  }
  if (slot >= G_AISLE && slot < G_APSE) {  // stories in medallions
    float bw = .23f, r = hw - bw - .03f, pitch = 2 * r * 1.02f;
    mosaic(I, q, .16f, (slot + li) % 3 == 1 ? 1 : 0, gA, gB, GOLD, s);
    int n = (int)floorf((y - .10f) / pitch);
    float cy = .10f + (n + .5f) * pitch;
    bool room = cy + r < W.h * .93f;
    for (int e = -1; e <= 1; e++) {
      f2 c = q - v2((e ? e : 9) * (hw - bw), .10f + (n + (y > cy ? 1 : 0)) * pitch - y + p.y);
      c.y = y - (.10f + (n + (y > cy ? 1 : 0)) * pitch);
      if (e) {
        I.shape(sdFoil(c, r * .40f, 6, 0), tint(warm ? AZURE : RUBY, s + n), .009f);
        I.shape(sdFoil(c, r * .27f, 6, .5f), tint(WHITE, s + n + 1), .008f);
        I.shape(simd_length(c) - r * .10f, tint(GOLD, s + n + 2), .008f);
      }
    }
    if (room && n >= 0) medallion(I, v2(q.x, y - cy), r, (n + slot) % 3, s + n * 7);
    border(I, dEdge, along, bw, warm ? BLUE : RUBY, warm ? GREEN : BLUE, GOLD, s);
    return;
  }
  if (slot >= G_CHAPEL && slot < G_TOWER) {  // narrow lights: medallions and climbing leaves
    float bw = .13f, r = hw - bw - .015f, pitch = 2 * r * 1.75f;
    mosaic(I, q, .10f, 0, gA, gB, GOLD, s, .007f);
    int n = (int)floorf(y / pitch);
    float cy = (n + .5f) * pitch;
    if (slot == G_CHAPEL + 1) {
      I.c = tint(BLUE, cellId((int)floorf(y / .35f), 1, s));
      I.clear();
      I.cut(fabsf(fract(y / .35f + .5f) - .5f) * .35f);
      vine(I, v2(q.x, y), .62f, WHITE, LEAF, s);
    } else {
      f2 c = v2(q.x, y - floorf(y / pitch + .5f) * pitch);
      I.shape(sdFoil(c, r * .52f, 4, 0), tint(GREEN, s + n), .008f);
      I.shape(sdFoil(c, r * .30f, 4, PI / 4), tint(GOLD, s + n + 3), .008f);
      if (cy + r < W.h * .92f) medallion(I, v2(q.x, y - cy), r, (n + slot) % 2, s + n * 5);
    }
    border(I, dEdge, along, bw, warm ? AZURE : RUBY, warm ? RUBY : BLUE, GOLD, s);
    return;
  }
  // Tall figures under canopies, one above the other
  float bw = clampf(hw * .24f, .12f, .17f), top = L->A.y0 + L->A.h - W.sill;
  int tiers = std::max(1, (int)lroundf(top / 4.7f));
  float th = (top - hw * .55f) / tiers;
  int t = std::min(tiers - 1, (int)floorf(y / th));
  float y0 = t * th, ihw = hw - bw;
  bool blueField = ((t + li + slot) & 1) == 0;
  mosaic(I, q, .13f, blueField ? 0 : 2, blueField ? BLUE : RUBY, blueField ? RUBY : FLAME, blueField ? GOLD : AZURE,
         s + t);
  float base = std::min(.62f, th * .16f), gab = ihw * 1.25f + ihw * .55f, colTop = y0 + th - gab,
        H = colTop - y0 - base + ihw * .05f;
  uint32_t fs = s + t * 19;
  if (y - y0 < base) {  // panel at the foot: arms of the givers
    I.c = tint(warm ? GREEN : MURREY, fs);
    I.clear();
    I.cut(fabsf(fabsf(q.x) - ihw * .5f));
    f2 c = v2(q.x, y - y0 - base * .5f);
    float sh = std::max(sdBox(c - v2(0, base * .08f), v2(base * .30f, base * .34f)),
                        simd_length(v2(fabsf(c.x) + base * .25f, c.y - base * .16f)) - base * .62f);
    I.shape(sh - .02f, tint(GOLD, fs + 1), .009f);
    uint32_t h = hash32(fs);
    I.shape(sh, tint(h & 1 ? AZURE : RUBY, h), .008f);
    if (sh < 0) {
      if (h & 2) I.shape(std::max(sh, fabsf(c.x + c.y) * .7f - base * .07f), tint(WHITE, h >> 3), .008f);
      else I.shape(sdFoil(c - v2(0, base * .05f), base * .15f, 3, PI / 2), tint(GOLD, h >> 5), .008f);
    }
    I.cut(fabsf(y - y0 - base), .012f);
    I.cut(fabsf(y - y0), .012f);
  } else {
    float fy = y0 + base;
    f2 q2 = v2(q.x, y);
    I.shape(std::max(y - fy - .07f, fy - y), tint(LEAF, fs + 9), .009f);
    canopy(I, q2, fy, colTop, ihw, fs + 21);
    float hgt = std::min(H * .93f, ihw * 6.4f), sx = clampf(ihw * .84f / (.27f * hgt / 1.8f), .8f, 1.45f);
    saint(I, q2, v2(0, fy + .06f), hgt, sx, (slot * 3 + li * 5 + t * 2) % 8, fs, .0095f);
  }
  border(I, dEdge, along, bw, warm ? BLUE : RUBY, warm ? RUBY : BLUE, GOLD, s);
}

static void paintRose(Ink& I, f2 p, float R, const RoseSpec& S, int slot) {
  // one arm glows red, the other blue
  uint32_t s = 5000 + slot * 77;
  float r = simd_length(p), a = atan2f(p.y, p.x), st = 2 * PI / S.n;
  bool red = slot == G_ROSE_T;
  f3 A = red ? RUBY : BLUE, B = red ? BLUE : RUBY;
  mosaic(I, p, .16f, 0, A, B, GOLD, s);
  int m = (int)lroundf(a / st);
  float am = m * st;
  int mk = ((m % S.n) + S.n) % S.n;
  if (r < S.r0 * R + .04f) {
    I.c = tint(GOLD, s);
    I.clear();
    float d = r - S.r0 * R * .80f;
    I.cut(fabsf(sinf(a * 8)) * r * .125f, .008f);
    I.line(fabsf(sinf(a * 8 + PI / 2)) * r * .1f, .02f, r > S.r0 * R * .84f ? .8f : 0);
    I.shape(d, tint(BLUE, s + 1), .010f);
    I.shape(d + .05f, tint(RUBY, s + 2), .009f);
    I.shape(d + .10f, tint(AZURE, s + 3), .009f);
    if (d < -.08f) saint(I, p, v2(0, -S.r0 * R * 1.25f), S.r0 * R * 1.98f, 1.15f, 4, s, .009f);
    return;
  }
  // Long petals: a border, a climbing leaf, a figure in a roundel
  f2 u = v2(cosf(am), sinf(am)), q = v2(simd_dot(p, v2(-u.y, u.x)), simd_dot(p, u));
  q.x = -q.x;
  float t = tanf(st / 2);
  if (r > S.r0 * R && q.y < S.r2 * R + t * S.r2 * R * 1.0f) {
    float hw = std::min(q.y, S.r2 * R) * t - .055f, dE = hw - fabsf(q.x);
    if (q.y > S.r2 * R) {
      float hs = S.r2 * R * t - .055f;
      dE = -sdArch(v2(q.x, q.y - S.r2 * R), hs, 0, hs * 1.15f);
    }
    if (dE > -.03f) {
      f3 g = mk & 1 ? A : B;
      int k = (int)floorf(q.y / .30f);
      I.c = tint(g, cellId(k, mk, s));
      I.clear();
      I.cut(fabsf(fract(q.y / .30f + .5f) - .5f) * .30f, .008f);
      float wv = q.y - S.r0 * R;
      {
        int n = (int)floorf(wv / .34f);
        float w = fract(wv / .34f) * .34f - .17f, wd = std::min(.14f, hw * .5f);
        f2 l = v2(fabsf(q.x) - wd * .75f, w);
        I.shape(sdLeaf(rot(l, .8f), .27f, .10f), tint(n & 1 ? LEAF : WHITE, cellId(n, mk, s + 5)), .008f);
        I.shape(fabsf(q.x) - .018f, tint(GOLD, s + mk), .007f);
      }
      float cr = S.r2 * R * .98f, rr = S.r2 * R * t * .76f;
      f2 c = v2(q.x, q.y - cr);
      I.shape(simd_length(c) - rr, tint(GOLD, s + mk * 3), .010f);
      I.shape(simd_length(c) - rr * .88f, tint(mk & 1 ? AZURE : FLAME, s + mk * 5), .009f);
      if (simd_length(c) < rr * .88f)
        saint(I, v2(q.x, q.y), v2(0, cr - rr * .92f), rr * 1.62f, 1.25f, mk % 8, s + mk, .008f);
      if (dE < .065f) {
        int b = (int)floorf(q.y / .17f);
        I.clear();
        I.c = tint(b & 1 ? WHITE : (mk & 1 ? GOLD : AZURE), cellId(b, mk + 50, s));
        I.cut(fabsf(fract(q.y / .17f + .5f) - .5f) * .17f, .007f);
        I.cut(fabsf(dE - .065f), .008f);
      }
      return;
    }
  }
  int o = (int)floorf(a / st);
  float ao = (o + .5f) * st;
  int ok = ((o % S.n) + S.n) % S.n;
  float rr = S.r3 * R * sinf(PI / S.n) * S.fill;
  f2 v = v2(cosf(ao), sinf(ao)), c = v2(-simd_dot(p, v2(-v.y, v.x)), simd_dot(p, v) - S.r3 * R);
  if (simd_length(c) < rr) {
    I.c = tint(ok & 1 ? B : A, s + ok);
    I.clear();
    float ca = atan2f(c.y, c.x);
    I.cut(fabsf(sinf(ca * 2 + PI / 2)) * simd_length(c) * .5f + (simd_length(c) < rr * .6f ? 9 : 0), .008f);
    float f = sdFoil(c, rr * .90f, 4, 0);
    I.line(fabsf(f + .05f), .010f, .8f);
    I.shape(simd_length(c) - rr * .60f, tint(GOLD, s + ok * 3), .010f);
    I.shape(simd_length(c) - rr * .53f, tint(ok & 1 ? AZURE : RUBY, s + ok * 7), .009f);
    if (simd_length(c) < rr * .53f)
      saint(I, c, v2(0, -rr * .62f), rr * 1.08f, 1.2f, (ok * 3 + 1) % 8, s + ok * 11, .008f, true);
    return;
  }
  f2 w = p - u * S.r4 * R;
  if (simd_length(w) < S.q * R + .02f) {
    rosette(I, rot(w, -am), S.q * R + .02f, 6, RUBY, WHITE, s + mk);
    return;
  }
  f2 e = p - u * (S.r3 * R * 1.0f + 0);
  (void)e;
}

void paintGlass(int w, int h, std::vector<std::vector<uint8_t>>& out) {
  using namespace plan;
  out.assign(G_COUNT, {});
  std::vector<Win> W(G_COUNT, makeWin(1, 0, 4, 1, 0));
  for (int i = 0; i < 8; i++) W[G_CLERE + i] = makeWin(BL / 2 - .92f, yClr, 31.7f, 5.05f, 2);
  for (int i = 0; i < 6; i++) W[G_AISLE + i] = makeWin(2.05f, 4.6f, 9.6f, 3.7f, 1);
  float ch = 2 * NW * sinf(PI / 14) / 2 - .66f;
  for (int i = 0; i < 7; i++) W[G_APSE + i] = makeWin(ch, yClr, 33.6f, 2.7f, 1);
  for (int i = 0; i < 4; i++) W[G_LANCET + i] = makeWin(.92f, 4.6f, 9.0f, 1.9f, 0);
  for (int i = 0; i < 3; i++) W[G_CHAPEL + i] = makeWin(.53f, 3.9f, 10.6f, 1.45f, 0);
  for (int i = 0; i < 2; i++) W[G_TOWER + i] = makeWin(1.35f, 22.6f, 31.2f, 2.6f, 1);
  for (int k = 0; k < STATUES; k++) statue(k, true);
  dispatch_apply(STATUES, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t k) { figMap((int)k); });
  for (auto& o : out) o.resize((size_t)w * h * 4);
  const Win* pw = W.data();
  std::vector<uint8_t>* po = out.data();
  const int band = 64, bands = (h + band - 1) / band;
  dispatch_apply(G_COUNT * bands, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t job) {
    int slot = (int)(job / bands), b = (int)(job % bands);
    bool rose = slot >= G_ROSE_T;
    float R = slot == G_ROSE_W ? 5.25f - .06f : 5.85f - .06f;
    const Win& q = pw[slot];
    float sx = rose ? 2 * R : q.w, sy = rose ? 2 * R : q.h;
    for (int y = b * band; y < std::min(h, (b + 1) * band); y++)
      for (int x = 0; x < w; x++) {
        Ink I;
        I.px = .5f * (sx / w + sy / h);
        f2 p = v2((x + .5f) / w * sx - sx / 2, (1 - (y + .5f) / h) * sy);
        if (rose) {
          p.y -= R;
          paintRose(I, p, R, slot == G_ROSE_W ? ROSE_W : ROSE_T, slot);
        } else {
          p.y += q.sill;
          paintWin(I, p, q, slot);
        }
        f2 g = p * 9 + v2(slot * 13, 0);
        float streak = .82f + .36f * (vnoise(v2(g.x * 1.0f, g.y * .45f), 3) * .6f + vnoise(g * 3.1f, 4) * .4f),
              seedy = vnoise(p * 160, 5) > .93f ? .90f : 1, dirt = mix(.50f, 1, smooth(0, .035f, I.near)),
              pit = 1 - .30f * smooth(.55f, .85f, vnoise(p * 2.3f, 6) * .6f + vnoise(p * 31, 7) * .4f);
        float bar = fabsf(fract(p.y / .82f + .5f) - .5f) * .82f - .009f;  // iron bars that hold the panels
        f3 c = I.c * I.shade * streak * seedy * dirt * pit * (1 - I.lead) * (1 - .93f * I.paint) *
               (1 - clampf(.5f - bar / I.px, 0, 1));
        uint8_t* o = &po[slot][((size_t)y * w + x) * 4];
        for (int k = 0; k < 3; k++) o[k] = (uint8_t)lroundf(255 * sqrtf(clampf(c[k], 0, 1)));
        o[3] = 255;
      }
  });
}
