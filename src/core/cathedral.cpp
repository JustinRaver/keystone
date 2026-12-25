#include "plan.h"
#include <dispatch/dispatch.h>
using namespace plan;

float zoneOf(float x) { return clampf((50.0f - x) / 119.0f, 0, 1); }
Xf frameAt(f3 o, f3 x, f3 z) {
  Xf f;
  f.o = o;
  f.x = norm(x);
  f.z = norm(z);
  return f;
}
static Xf sideFrame(float x, float side) { return frameAt(v3(x, 0, 0), v3(1, 0, 0), v3(0, 0, side)); }

void floorBay(Builder& b, float x0, float x1, float z0, float z1, float zone, int pattern) {
  // small black and white slabs, a new pattern in every bay
  when(b, S_FLOOR, zone, -1, 1);
  b.kind = K_FLOOR;
  const float s = pattern ? .37f : .74f;
  int nx = std::max(1, (int)lroundf((x1 - x0) / s)), nz = std::max(1, (int)lroundf((z1 - z0) / s));
  static const char* KEY[8] = {"11111110", "10000010", "10111010", "10101010",
                               "10100010", "10111110", "10000000", "11111111"};
  for (int i = 0; i < nx; i++)
    for (int j = 0; j < nz; j++) {
      // c, m: distance from the middle in half slabs
      int e = std::min(i, nx - 1 - i), c = 2 * j - nz + 1, m = 2 * i - nx + 1;
      bool dark;
      int a = abs(c), g = abs(m);
      switch (pattern) {
        case 0: dark = (i + j) % 2 == 0; break;
        // lozenges round the middle
        case 1: dark = e == 0 ? true : ((a + g) / 4) % 2 == 0; break;
        // Greek key
        case 2: dark = e == 0 ? true : KEY[i % 8][(j + (i / 8 % 2) * 4) % 8] == '1'; break;
        // squares inside squares
        case 3: {
          int u = (i % 10) * 2 - 9, v = (j % 10) * 2 - 9;
          dark = (std::max(abs(u), abs(v)) / 2 + (i / 10 + j / 10)) % 2 == 0;
          break;
        }
        // woven bands
        case 4: {
          int u = (i + j) % 8, v = ((i - j) % 8 + 8) % 8;
          dark = u < 2 || v < 2 ? (u < 2) != (v < 2) : (u + v) % 4 == 0;
          break;
        }
        // a turning wheel under the crossing
        default: {
          float r = sqrtf((float)(a * a + g * g)) * .5f;
          dark =
              r < 17
                  ? ((int)(r / 1.6f) + (int)floorf((atan2f((float)c, (float)m) + PI) / (2 * PI) * 24 + r * .35f)) % 2 ==
                        0
                  : (i + j) % 2 == 0;
          break;
        }
      }
      b.mat = dark ? M_FLOOR_DARK : M_FLOOR;
      b.box(v3(mix(x0, x1, i / (float)nx), -.12f, mix(z0, z1, j / (float)nz)),
            v3(mix(x0, x1, (i + 1) / (float)nx), b.rnd(-.0012f, .0012f), mix(z0, z1, (j + 1) / (float)nz)), .003f);
    }
  b.mat = M_STONE;
}

void buildCathedral(Scene& out, const std::string& only) {
  Jobs J;
  for (int i = 0; i < NAVE; i++)
    for (int s = -1; s <= 1; s += 2) {
      float x = XN0 - (i + 1) * BL;
      J.add("nave", [=](Builder& b) {
        BayOpt o;
        o.zone = zoneOf(x + BL / 2);
        o.tex = i * 2 + (s > 0);
        o.pier = i < NAVE - 1;
        b.push(sideFrame(x, s));
        sideBay(b, o);
        aisleBay(b, o);
        if (i < NAVE - 1) buttress(b, o.zone);
        b.pop();
      });
    }
  for (int i = 0; i < NAVE; i++) {
    float x = XN0 - (i + 1) * BL;
    J.add("nave", [=](Builder& b) {
      float z = zoneOf(x + BL / 2);
      b.push(Xf::move(x, 0, 0));
      highRib(b, z);
      highBay(b, BL, z);
      roofBay(b, BL, z);
      b.pop();
      floorBay(b, x, x + BL, -NW, NW, z, 1 + i % 4);
      floorBay(b, x, x + BL, NW, AI, z, 0);
      floorBay(b, x, x + BL, -AI, -NW, z, 0);
    });
  }
  eastEnd(J);
  westFront(J);
  fittings(J);
  site(J);
  yard(J);
  J.add("chips", [](Builder& b) {  // shapes for the splinters of a fall; they never stand anywhere
    b.tFixed = 99;
    b.kind = K_ORNAMENT;
    b.mat = M_STONE;
    for (int i = 0; i < 40; i++) {
      f3 c[8];
      for (int k = 0; k < 8; k++)
        c[k] = v3((k & 1 ? .5f : -.5f) * b.rnd(.35f, 1), (k & 2 ? .5f : -.5f) * b.rnd(.35f, 1),
                  (k & 4 ? .5f : -.5f) * b.rnd(.35f, 1));
      b.hexa(c, 0);
    }
  });
  std::vector<Builder> bs(J.list.size());
  Builder* pb = bs.data();
  Jobs* pj = &J;
  const std::string* po = &only;
  dispatch_apply(bs.size(), dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t i) {
    if (!po->empty() && po->find(pj->list[i].first) == std::string::npos) return;
    pb[i].zone = (uint16_t)i;
    pb[i].seed = hash32((uint32_t)i * 7919u + 13);
    pj->list[i].second(pb[i]);
  });
  for (auto& j : J.list)
    out.group.push_back(j.first == "site"    ? 1
                        : j.first == "nave"  ? 0
                        : j.first == "east"  ? 2
                        : j.first == "west"  ? 3
                        : j.first == "yard"  ? 5
                        : j.first == "chips" ? 6
                                             : 4);
  size_t np = 0, ni = 0, ns = 0;
  for (auto& b : bs) {
    np += b.pos.size();
    ni += b.idx.size();
    ns += b.stones.size();
  }
  out.pos.reserve(np);
  out.idx.reserve(ni);
  out.prim.reserve(ni / 3);
  out.stones.reserve(ns);
  for (auto& b : bs) {
    out.add(b);
    b = Builder();
  }
}
