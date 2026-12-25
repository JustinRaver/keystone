// Figures are described as distance fields and turned into meshes once.
#include "plan.h"
#include <mutex>

typedef std::function<float(f3)> Field;
static float smin(float a, float b, float k) {
  float h = clampf(.5f + .5f * (b - a) / k, 0, 1);
  return mix(b, a, h) - k * h * (1 - h);
}
static float smax(float a, float b, float k) { return -smin(-a, -b, k); }
static float ell(f3 p, f3 r) {
  float k0 = simd_length(p / r), k1 = simd_length(p / (r * r));
  return k1 > 1e-6f ? k0 * (k0 - 1) / k1 : -simd_reduce_min(r);
}
static float cap(f3 p, f3 a, f3 b, float r0, float r1) {
  f3 q = p - a, d = b - a;
  float h = clampf(simd_dot(q, d) / simd_dot(d, d), 0, 1);
  return simd_length(q - d * h) - mix(r0, r1, h);
}
static float boxd(f3 p, f3 h, float r) {
  f3 q = simd_abs(p) - h + r;
  f3 m = simd_max(q, v3(0, 0, 0));
  return simd_length(m) + std::min(simd_reduce_max(q), 0.0f) - r;
}

static Mesh surfaceNets(const Field& f, f3 lo, f3 hi, float h) {
  int nx = (int)ceilf((hi.x - lo.x) / h) + 1, ny = (int)ceilf((hi.y - lo.y) / h) + 1,
      nz = (int)ceilf((hi.z - lo.z) / h) + 1;
  std::vector<float> v(nx * ny * nz);
  auto at = [&](int x, int y, int z) -> float& { return v[(z * ny + y) * nx + x]; };
  for (int z = 0; z < nz; z++)
    for (int y = 0; y < ny; y++)
      for (int x = 0; x < nx; x++) at(x, y, z) = f(lo + v3(x, y, z) * h);
  std::vector<int> id((nx - 1) * (ny - 1) * (nz - 1), -1);
  auto cell = [&](int x, int y, int z) -> int& { return id[(z * (ny - 1) + y) * (nx - 1) + x]; };
  Mesh m;
  for (int z = 0; z + 1 < nz; z++)
    for (int y = 0; y + 1 < ny; y++)
      for (int x = 0; x + 1 < nx; x++) {
        float c[8];
        int neg = 0;
        for (int k = 0; k < 8; k++) {
          c[k] = at(x + (k & 1), y + ((k >> 1) & 1), z + (k >> 2));
          neg += c[k] < 0;
        }
        if (neg == 0 || neg == 8) continue;
        f3 s = v3(0, 0, 0);
        int n = 0;
        for (int k = 0; k < 8; k++)
          for (int a = 0; a < 3; a++) {
            int o = k | (1 << a);
            if (o == k || (c[k] < 0) == (c[o] < 0)) continue;
            f3 p = v3(k & 1, (k >> 1) & 1, k >> 2), q = v3(o & 1, (o >> 1) & 1, o >> 2);
            s += mix(p, q, c[k] / (c[k] - c[o]));
            n++;
          }
        cell(x, y, z) = (int)m.p.size();
        m.p.push_back(lo + (v3(x, y, z) + s / (float)n) * h);
      }
  auto quad = [&](int a, int b, int c, int d) {
    if (a < 0 || b < 0 || c < 0 || d < 0) return;
    m.i.insert(m.i.end(), {(uint32_t)a, (uint32_t)b, (uint32_t)c, (uint32_t)a, (uint32_t)c, (uint32_t)d});
  };
  for (int z = 1; z + 1 < nz; z++)
    for (int y = 1; y + 1 < ny; y++)
      for (int x = 1; x + 1 < nx; x++) {
        bool s = at(x, y, z) < 0;
        if (s != (at(x + 1, y, z) < 0))
          quad(cell(x, y - 1, z - 1), cell(x, y, z - 1), cell(x, y, z), cell(x, y - 1, z));
        if (s != (at(x, y + 1, z) < 0))
          quad(cell(x - 1, y, z - 1), cell(x, y, z - 1), cell(x, y, z), cell(x - 1, y, z));
        if (s != (at(x, y, z + 1) < 0))
          quad(cell(x - 1, y - 1, z), cell(x, y - 1, z), cell(x, y, z), cell(x - 1, y, z));
      }
  float e = h * .6f;
  for (f3 p : m.p)
    m.n.push_back(norm(v3(f(p + v3(e, 0, 0)) - f(p - v3(e, 0, 0)), f(p + v3(0, e, 0)) - f(p - v3(0, e, 0)),
                          f(p + v3(0, 0, e)) - f(p - v3(0, 0, e)))));
  return m;
}

// Robed column figures in the manner of Chartres: long, still, with fine vertical folds
float figure(f3 p, int kind, int* part) {
  const bool king = kind == 0 || kind == 3 || kind == 6, bishop = kind == 1 || kind == 5,
             woman = kind == 4 || kind == 7;
  float lean = .012f * sinf(p.y * 2.2f + kind);
  f3 q = p;
  q.x -= lean;
  static const float Y[] = {0, .10f, .55f, .95f, 1.18f, 1.36f, 1.45f, 1.50f, 1.56f},
                     RX[] = {.225f, .215f, .175f, .165f, .170f, .200f, .175f, .085f, .050f},
                     RZ[] = {.180f, .170f, .140f, .130f, .135f, .125f, .100f, .065f, .048f};
  int i = 0;
  while (i < 7 && q.y > Y[i + 1]) i++;
  float t = clampf((q.y - Y[i]) / (Y[i + 1] - Y[i]), 0, 1);
  t = t * t * (3 - 2 * t);
  float rx = mix(RX[i], RX[i + 1], t), rz = mix(RZ[i], RZ[i + 1], t), a = atan2f(q.x / rx, q.z / rz);
  float body = (sqrtf((q.x * q.x) / (rx * rx) + (q.z * q.z) / (rz * rz)) - 1) * std::min(rx, rz);
  float low = smooth(1.30f, .50f, q.y), n = woman ? 13 : 11;
  float fold = fabsf(sinf(a * n * .5f + sinf(q.y * 3 + kind) * .35f + kind));
  body -= (powf(fold, .7f) - .5f) * .030f * (.25f + .75f * low);
  // The mantle hangs in loops across the front
  float mantle = smooth(.35f, .55f, q.y) * smooth(1.32f, 1.05f, q.y) * smooth(-.2f, .5f, cosf(a));
  {
    float u = (q.y * 1.0f + (kind & 1 ? 1 : -1) * q.x * 1.1f + q.x * q.x * 6) * 5.2f,
          k = fabsf(u - floorf(u) - .5f) * 2;
    body -= mantle * .017f * (powf(k, 1.6f) - .4f);
  }
  float d = std::max(body, -q.y + .0f);
  d = std::max(d, q.y - 1.58f);
  // Arms: one holds something, the other rests on it
  float s = kind & 1 ? 1 : -1;
  f3 sh0 = v3(-.185f, 1.40f, 0), sh1 = v3(.185f, 1.40f, 0), el0 = v3(-.235f, 1.10f, .03f), el1 = v3(.235f, 1.10f, .03f),
     h0 = v3(-.06f - .02f * s, 1.13f + .05f * s, .19f), h1 = v3(.07f, 1.15f - .06f * s, .19f);
  float arm = std::min(cap(q, sh0, el0, .070f, .062f), cap(q, sh1, el1, .070f, .062f));
  arm = smin(arm, std::min(cap(q, el0, h0, .066f, .040f), cap(q, el1, h1, .066f, .040f)), .03f);
  arm += .0028f * sinf(q.y * 46 + q.x * 60);
  float best = 1e9f;
  int bp = F_ROBE;
  auto see = [&](float v, int k) {
    if (v < best) {
      best = v;
      bp = k;
    }
  };
  if (part) {
    float w = .035f + .085f * clampf((1.42f - q.y) / 1.42f, 0, 1);
    bool across = kind == 1 || kind == 2 || kind == 6 || kind == 4;
    bool cloak = across ? (q.y < 1.40f && q.y > .34f + (kind & 1 ? 1 : -1) * q.x * 1.9f)
                        : fabsf(q.x + .015f * sinf(q.y * 5)) > w;
    see(d, cloak && q.y > .16f ? F_MANTLE : F_ROBE);
    see(arm - .004f, F_SLEEVE);
  }
  d = smin(d, arm, .035f);
  float hands = std::min(simd_length(q - h0) - .034f, simd_length(q - h1) - .034f);
  if (part) see(hands - .004f, F_SKIN);
  d = smin(d, hands, .012f);
  // Head
  f3 hd = q - v3(0, 1.655f, .022f);
  float head = ell(hd, v3(.077f, .108f, .092f));
  head = smin(head, cap(q, v3(0, 1.48f, .0f), v3(0, 1.60f, .012f), .047f, .043f), .02f);
  head = smin(head, cap(hd, v3(0, .020f, .088f), v3(0, -.018f, .108f), .010f, .015f), .012f);
  head = smax(head, -(simd_length(hd - v3(-.032f, .016f, .100f)) - .020f), .012f);
  head = smax(head, -(simd_length(hd - v3(.032f, .016f, .100f)) - .020f), .012f);
  head = smin(
      head,
      std::min(simd_length(hd - v3(-.032f, .012f, .078f)) - .014f, simd_length(hd - v3(.032f, .012f, .078f)) - .014f),
      .004f);
  head = smin(head, cap(hd, v3(-.020f, -.048f, .086f), v3(.020f, -.048f, .086f), .008f, .008f), .008f);
  if (part) see(head, F_SKIN);
  if (!woman) {
    float beard = ell(hd - v3(0, -.095f, .060f), v3(.052f, .075f, .045f)) + .005f * sinf(hd.x * 190 + sinf(hd.y * 60));
    if (part) see(beard - .004f, F_HAIR);
    head = smin(head, beard, .022f);
    float hair =
        ell(hd - v3(0, -.010f, -.030f), v3(.098f, .125f, .092f)) + .006f * sinf(hd.y * 85 + sinf(a * 5) * 1.5f);
    hair = std::max(hair, hd.z - .045f);
    if (part) see(hair - .002f, F_HAIR);
    head = smin(head, hair, .012f);
  } else {
    float veil = ell(hd - v3(0, -.015f, -.020f), v3(.108f, .150f, .104f));
    veil = std::max(veil, -(ell(hd - v3(0, -.012f, .075f), v3(.070f, .100f, .080f))));
    veil = smin(veil, cap(q, v3(-.10f, 1.52f, -.02f), v3(-.15f, 1.36f, .02f), .03f, .05f), .05f);
    veil = smin(veil, cap(q, v3(.10f, 1.52f, -.02f), v3(.15f, 1.36f, .02f), .03f, .05f), .05f);
    if (part) see(veil - .003f, F_VEIL);
    head = smin(head, veil + .0025f * sinf(q.y * 60 + a * 6), .008f);
  }
  d = smin(d, head, .012f);
  float ra = sqrtf(hd.x * hd.x + (hd.z + .004f) * (hd.z + .004f)), ha = atan2f(hd.x, hd.z);
  if (king || kind == 7) {
    float top = .115f + .030f * powf(fabsf(cosf(ha * 4)), 3);
    float ring = std::max(fabsf(ra - .092f) - .011f, std::max(hd.y - top, .062f - hd.y));
    if (part) see(ring - .003f, F_CROWN);
    d = std::min(d, ring);
  }
  if (bishop) {
    float w = 1 - clampf((hd.y - .07f) / .20f, 0, 1);
    float mitre = std::max(ell(v3(hd.x, 0, hd.z), v3(.090f * (.35f + .65f * w), 1, .080f * (.25f + .75f * w))),
                           std::max(hd.y - .27f, .065f - hd.y));
    if (part) see(mitre - .003f, F_CROWN);
    d = smin(d, mitre, .006f);
  }
  if (kind == 2) {
    float halo = std::max(fabsf(hd.z + .085f) - .012f, sqrtf(hd.x * hd.x + hd.y * hd.y) - .165f);
    if (part) see(halo, F_HALO);
    d = std::min(d, halo);
  }
  float before = d;
  // What they hold: sceptre, crosier, book, scroll, palm, church, harp, lily
  f3 m = (h0 + h1) / 2;
  switch (kind) {
    case 0:
    case 6:
      d = std::min(d, cap(q, h1 + v3(0, -.12f, .02f), h1 + v3(.03f, .42f, .0f), .010f, .012f));
      d = std::min(d, simd_length(q - h1 - v3(.031f, .45f, 0)) - .030f);
      break;
    case 1:
    case 5: {
      d = std::min(d, cap(q, v3(.17f, .02f, .17f), v3(.13f, 1.72f, .15f), .012f, .012f));
      f3 c = q - v3(.075f, 1.74f, .15f);
      d = std::min(d, simd_length(v3(simd_length(v3(c.x, c.y, 0)) - .055f, c.z, 0)) - .013f);
      break;
    }
    case 2:
    case 3: d = std::min(d, boxd(q - m - v3(0, .03f, .035f), v3(.085f, .110f, .026f), .008f)); break;
    // mother and child
    case 4:
      d = smin(d, ell(q - v3(.055f, 1.22f, .17f), v3(.070f, .115f, .062f)), .01f);
      d = smin(d, simd_length(q - v3(.062f, 1.37f, .175f)) - .050f, .012f);
      break;
    case 7:
      d = std::min(d, cap(q, h1, h1 + v3(.04f, .30f, .03f), .009f, .006f));
      d = std::min(d, ell(q - h1 - v3(.045f, .34f, .035f), v3(.022f, .060f, .022f)));
      break;
  }
  if (part) {
    if (d < before - 1e-6f) see(d - .003f, F_ATTR);
    see(std::max(sqrtf(q.x * q.x + q.z * q.z) - .235f, fabsf(q.y + .035f) - .045f), F_FOOT);
    *part = bp;
  }
  d = std::min(d, std::max(sqrtf(q.x * q.x + q.z * q.z) - .235f, fabsf(q.y + .035f) - .045f));  // foot stone
  return d;
}
const Mesh& statue(int kind, bool fine) {
  static Mesh M[STATUES][2];
  static std::once_flag f[STATUES][2];
  int k = kind % STATUES, r = fine ? 1 : 0;
  std::call_once(f[k][r], [=] {
    M[k][r] = surfaceNets([k](f3 p) { return figure(p, k); }, v3(-.34f, -.10f, -.27f), v3(.34f, 2.0f, .34f),
                          fine ? .0125f : .024f);
  });
  return M[k][r];
}
void placeStatue(Builder& b, f3 at, f3 face, float height, int kind, bool fine) {
  uint8_t km = b.mat;
  b.mat = km == M_STONE ? (uint8_t)M_CARVED : km;
  b.begin();
  Xf x;
  x.z = norm(face);
  x.x = norm(simd_cross(v3(0, 1, 0), x.z));
  x.o = at;
  b.mesh(statue(kind, fine), x.then(Xf::scale(height / 1.80f)));
  b.end();
  b.mat = km;
}

// Pilgrims in long hooded cloaks: two that stand, one with a staff, a woman, one who kneels
static float folk(f3 p, int kind) {
  bool kneel = kind == 4;
  float H = kneel ? 1.18f : 1.72f;
  f3 q = p;
  float lean = kneel ? .10f : .03f;
  q.z -= lean * smooth(.5f, 1.6f, q.y / H * 1.6f);
  static const float Y[] = {0, .06f, .35f, .62f, .80f, .87f}, RX[] = {.300f, .290f, .235f, .235f, .205f, .10f},
                     RZ[] = {.270f, .260f, .205f, .165f, .135f, .10f};
  float u = q.y / H;
  int i = 0;
  while (i < 4 && u > Y[i + 1]) i++;
  float t = clampf((u - Y[i]) / (Y[i + 1] - Y[i]), 0, 1);
  t = t * t * (3 - 2 * t);
  float rx = mix(RX[i], RX[i + 1], t), rz = mix(RZ[i], RZ[i + 1], t);
  if (kneel && u < .4f) {
    rz *= 1.45f - u;
    q.z += .10f;
  }
  float a = atan2f(q.x / rx, q.z / rz),
        d = (sqrtf(q.x * q.x / (rx * rx) + q.z * q.z / (rz * rz)) - 1) * std::min(rx, rz);
  float low = smooth(.75f, .15f, u);
  d -= .020f * low * sinf(a * 8 + sinf(q.y * 3 + kind) * .8f) + .008f * low * sinf(a * 17 + kind);
  d = std::max(d, -q.y);
  d = std::max(d, u * H - .90f * H);
  f3 h = q - v3(0, H * .915f, .035f);
  float hood = ell(h, v3(.118f, .155f, .135f));
  hood = smin(hood, cap(h, v3(0, .03f, -.06f), v3(0, -.05f, -.17f), .06f, .025f), .05f);
  hood = smax(hood, -ell(h - v3(0, -.015f, .125f), v3(.072f, .105f, .105f)), .012f);
  hood = smin(hood, ell(h - v3(0, -.17f, -.01f), v3(.185f, .085f, .150f)), .03f);
  d = smin(d, hood, .04f);
  d = std::min(d, ell(h - v3(0, -.010f, .035f), v3(.066f, .098f, .070f)));
  float sh = H * .80f, el = H * .60f, hz = .20f;
  f3 h0 = v3(-.05f, H * .665f, hz), h1 = v3(.05f, H * .665f, hz);
  if (kind == 2) h1 = v3(.22f, H * .74f, .22f);
  if (kind == 4) {
    h0.y += .10f;
    h1.y += .10f;
  }
  float arm = std::min({cap(q, v3(-.19f, sh, 0), v3(-.25f, el, .06f), .062f, .066f),
                        cap(q, v3(.19f, sh, 0), v3(.25f, el, .06f), .062f, .066f),
                        cap(q, v3(-.25f, el, .06f), h0, .066f, .062f), cap(q, v3(.25f, el, .06f), h1, .066f, .062f)});
  d = smin(d, arm, .03f);
  d = std::min(d, std::min(simd_length(q - h0 - v3(0, 0, .04f)) - .040f, simd_length(q - h1 - v3(0, 0, .04f)) - .040f));
  if (kind == 2) d = std::min(d, cap(q, v3(.25f, .0f, .30f), v3(.21f, 1.78f, .24f), .016f, .018f));
  if (kind == 3) d = smin(d, cap(q, v3(-.10f, H * .20f, -.16f), v3(-.04f, H * .52f, -.15f), .10f, .06f), .06f);
  return d;
}
void person(Builder& b, f3 at, f3 face, float height, int kind) {
  static Mesh M[5];
  static std::once_flag f[5];
  int k = kind % 5;
  std::call_once(f[k], [=] {
    M[k] = surfaceNets([k](f3 p) { return folk(p, k); }, v3(-.42f, -.03f, -.45f), v3(.42f, 1.86f, .48f), .0135f);
  });
  b.begin();
  Xf x;
  x.z = norm(face);
  x.x = norm(simd_cross(v3(0, 1, 0), x.z));
  x.o = at;
  b.mesh(M[k], x.then(Xf::scale(height / (k == 4 ? 1.18f : 1.72f))));
  b.end();
}
