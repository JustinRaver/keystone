// Masonry kit: every visible thing is a "stone" with its own triangles, centre and laying time.
#pragma once
#include <simd/simd.h>
#include <sys/mman.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

typedef simd_float3 f3;
typedef simd_float2 f2;
static const float PI = 3.14159265358979f;
static inline f3 v3(float x, float y, float z) { return simd_make_float3(x, y, z); }
static inline f2 v2(float x, float y) { return simd_make_float2(x, y); }
static inline float mix(float a, float b, float t) { return a + (b - a) * t; }
static inline f3 mix(f3 a, f3 b, float t) { return a + (b - a) * t; }
static inline f2 mix(f2 a, f2 b, float t) { return a + (b - a) * t; }
static inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static inline float smooth(float a, float b, float x) {
  x = clampf((x - a) / (b - a), 0, 1);
  return x * x * (3 - 2 * x);
}
static inline f3 norm(f3 a) {
  float l = simd_length(a);
  return l > 1e-12f ? a / l : v3(0, 1, 0);
}
static inline f2 norm(f2 a) {
  float l = simd_length(a);
  return l > 1e-12f ? a / l : v2(0, 1);
}

enum Mat : uint8_t {
  M_STONE = 0,
  M_STONE_OUT,
  M_WEB,
  M_FLOOR,
  M_FLOOR_DARK,
  M_LEAD,
  M_WOOD,
  M_IRON,
  M_GOLD,
  M_GLASS,
  M_GRASS,
  M_EARTH,
  M_PLASTER,
  M_TILE,
  M_FLAME,
  M_PIPE,
  M_CLOTH,
  M_WAX,
  M_PAVE,
  M_LEAF,
  M_WATER,
  M_OAK,
  M_SCAFFOLD,
  M_CARVED,
  M_LAMP,
  M_COUNT
};
enum Kind : uint8_t {
  K_WALL = 0,
  K_PIER,
  K_ARCH,
  K_RIB,
  K_WEB,
  K_BUTTRESS,
  K_FLYER,
  K_TRACERY,
  K_GLASS,
  K_ROOF,
  K_TIMBER,
  K_FLOOR,
  K_ORNAMENT,
  K_FURNITURE,
  K_LAND,
  K_TOWN,
  K_SCAFFOLD
};

struct PF3 {
  float x, y, z;
};
// three octahedral normals, material | seed << 8
struct Prim {
  uint32_t n[3];
  uint32_t meta;
};
struct Stone {
  uint32_t i0, in, v0, vn;  // its indices and its corners
  f3 lo, hi;
  float t, t2;  // laid at t; scaffolds and cranes leave again at t2
  uint8_t mat, kind;
  uint16_t zone;
  uint32_t seed;  // for the chances of its flight
  f3 mid() const { return (lo + hi) * 0.5f; }
};
const uint32_t BLOCK = 44, FACES = 12;  // triangles of a block with bevels; its six faces come first
struct Window {   // a sheet of glass; uv 0..1 over the rectangle, the texture alpha cuts the shape
  f3 o, u, v, n;  // corner, full edge vectors, normal towards the inside
  int tex;
  float open;  // share of the sky the outside can see
  float t;
  uint32_t firstStone;
};
struct Candle {
  f3 p;
  float power;
  float t;
  int group;
};

struct Xf {
  f3 x = v3(1, 0, 0), y = v3(0, 1, 0), z = v3(0, 0, 1), o = v3(0, 0, 0);
  f3 pt(f3 p) const { return o + x * p.x + y * p.y + z * p.z; }
  f3 dir(f3 d) const { return x * d.x + y * d.y + z * d.z; }
  Xf then(const Xf& b) const { return {dir(b.x), dir(b.y), dir(b.z), pt(b.o)}; }
  static Xf move(float a, float b, float c) {
    Xf r;
    r.o = v3(a, b, c);
    return r;
  }
  static Xf turn(float a) {
    Xf r;
    r.x = v3(cosf(a), 0, -sinf(a));
    r.z = v3(sinf(a), 0, cosf(a));
    return r;
  }
  static Xf scale(float s) {
    Xf r;
    r.x *= s;
    r.y *= s;
    r.z *= s;
    return r;
  }
  static Xf mirrorZ() {
    Xf r;
    r.z = v3(0, 0, -1);
    return r;
  }
  static Xf mirrorX() {
    Xf r;
    r.x = v3(-1, 0, 0);
    return r;
  }
};

uint32_t octEncode(f3 n);
f3 octDecode(uint32_t e);
uint32_t hash32(uint32_t x);

struct Profile {
  // closed outline, anticlockwise; each segment owns its end normals so that edges can be sharp
  std::vector<f2> p, na, nb;                  // na/nb: normal at the start/end of segment i (p[i] to p[i+1])
  std::vector<f2> nv;                         // averaged normal at a point, for offsets
  std::vector<int> cap;                       // triangles over the outline
  std::function<float(float, float)> radial;  // exact offset for outlines made of circles: radius(angle, offset)
  int n() const { return (int)p.size(); }
};
Profile makeProfile(std::vector<f2> pts, float crease = 38);
Profile circleProfile(int seg, float r = 1);
Profile rectProfile(float w, float h);
Profile polyProfile(int sides, float r = 1, float phase = 0);
Profile mirrored(std::vector<f2> half, float crease = 38);  // half outline from the bottom centre to the top centre
Profile radialProfile(int seg, const std::function<float(float)>& r, float crease = 38);
struct Disc {
  f2 c;
  float r;
};
// outline of overlapping discs around the origin
Profile unionProfile(int seg, std::vector<Disc> d, float crease = 38);
std::vector<f2> arcPts(f2 c, float r, float a0, float a1, int n);

struct Frame {
  f3 o, a, b, t;
};
struct Ring {
  Frame f;
  float off = 0, scale = 1;
};

struct Mesh {  // reusable carved shapes
  std::vector<f3> p, n;
  std::vector<uint32_t> i;
};

struct Arc2 {
  // half of a pointed arch: from the springing (s at y0) to the crown (0 at y0+h), the centre is on the springing line
  float s, y0, h, cx, R, a1;
  Arc2(float halfSpan, float springY, float rise);
  f2 at(float t, float off = 0) const;  // t 0..1, off = distance outwards from the curve
  f2 tan(float t) const;
  float len() const { return R * a1; }
  // stretch of the ring at its plumb joint
  float apex(float off) const {
    float r = R + off;
    return r / sqrtf(r * r - cx * cx);
  }
  float halfWidthAt(float y, float off = 0) const;  // half opening at a height, 0 above the crown
};

struct Builder {
  std::vector<PF3> pos;
  std::vector<uint32_t> idx;
  std::vector<Prim> prim;
  std::vector<Stone> stones;
  std::vector<Window> windows;
  std::vector<Candle> candles;

  Xf xf;
  std::vector<Xf> stack;
  uint8_t mat = M_STONE, kind = K_WALL;
  uint16_t zone = 0;
  float tA = 0, tB = 1, yA = 0, yB = 40, tJitter = 0.01f, tFixed = -1, tEnd = 9;
  int tint = -1;  // 0..255: one shade for a whole house
  uint32_t seed = 1;

  void push(const Xf& x) {
    stack.push_back(xf);
    xf = xf.then(x);
  }
  void pop() {
    xf = stack.back();
    stack.pop_back();
  }
  void sched(float a, float b, float y0, float y1) {
    tA = a;
    tB = b;
    yA = y0;
    yB = y1;
    tFixed = -1;
  }
  float rnd() {
    seed = hash32(seed + 0x9e3779b9u);
    return (seed >> 8) * (1.0f / 16777216.0f);
  }
  float rnd(float a, float b) { return a + (b - a) * rnd(); }

  void begin();
  void end();
  uint32_t vert(f3 local);
  void tri(uint32_t a, uint32_t b, uint32_t c, f3 na, f3 nb, f3 nc);  // normals in local space

  void hexa(const f3 c[8], float bevel = 0.012f);
  void box(f3 lo, f3 hi, float bevel = 0.012f);
  void loft(const Profile& P, const std::vector<Ring>& rings, bool cap0 = true, bool cap1 = true);
  void loftStone(const Profile& P, std::vector<Ring> rings, float bevel = 0.008f, bool cap0 = true, bool cap1 = true);
  void tube(const std::vector<f3>& path, const std::vector<f2>& radii, int sides, f3 side, bool closed = true);
  void mesh(const Mesh& m, const Xf& at);

  // Built from many stones
  void lathe(f3 c, const std::vector<f2>& ry, int seg, bool polygon = false, float phase = 0);
  void shaft(f3 base, float r, float y1, float drum, int seg = 14);
  void ribArc(const Profile& P, const std::function<Frame(float)>& at, float len, float stoneLen, int segPerStone,
              float bevel = 0.008f);
  void archRing(const Profile& P, const Arc2& A, f3 centre, f3 along, f3 up, float stoneLen, float off = 0,
                float w = 0);
  void lineRun(const Profile& P, f3 a, f3 b, f3 side, f3 up, float stoneLen, float bevel = 0.008f);
  typedef std::vector<f2> Spans;  // solid intervals of a wall at a height
  void ashlar(float v0, float v1, float w0, float w1, const std::function<void(float, Spans&)>& solid,
              float courseH = 0.42f, float blockL = 0.78f, int layers = 2, uint8_t matIn = 255, uint8_t matOut = 255);
  void web(const std::function<f3(float)>& A, const std::function<f3(float)>& B, f3 inside, float len, float courseW,
           float blockL, float thick, float camber);  // inside: a point under the vault
  void glass(const std::vector<f2>& outline, f3 o, f3 u, f3 v, f3 n, f2 size, int tex, float open);
};

// A row in whole pages of memory, which the GPU can read where they are. New elements are not set to zero
template <class T>
struct Pages {
  typedef T value_type;
  static const size_t PAGE = 16384;
  static size_t bytes(size_t n) { return (n * sizeof(T) + PAGE - 1) / PAGE * PAGE; }
  T* allocate(size_t n) {
    void* p = mmap(nullptr, bytes(n), PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
    if (p == MAP_FAILED) throw std::bad_alloc();
    return (T*)p;
  }
  void deallocate(T* p, size_t n) { munmap(p, bytes(n)); }
  template <class U>
  void construct(U* p) {
    ::new ((void*)p) U;
  }
  bool operator==(const Pages&) const { return true; }
};
template <class T>
using Row = std::vector<T, Pages<T>>;
// Gives the pages behind the first n elements back to the system; what was there reads as zero
template <class T>
void shed(Row<T>& row, size_t n) {
  const size_t from = Pages<T>::bytes(n), to = Pages<T>::bytes(row.size());
  if (from < to)
    mmap((char*)row.data() + from, to - from, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE | MAP_FIXED, -1, 0);
}
struct Scene {
  Row<PF3> pos;
  Row<uint32_t> idx;
  Row<Prim> prim;
  std::vector<Stone> stones;
  std::vector<Window> windows;
  std::vector<Candle> candles;
  // for each zone: 0 nave, 1 land and town, 2 east end, 3 west front, 4 furniture, 5 scaffolds and cranes (only while
  // building)
  std::vector<uint8_t> group;
  void add(Builder& b);
};
