// The measured plan. Metres. x: east (choir) is positive. y: up. z: south is positive.
#pragma once
#include "kit.h"

namespace plan {
const float NW = 7.2f;  // vessel axis to pier axis
const float AW = 7.6f;  // pier axis to aisle wall axis
const float BL = 7.4f;  // bay length
const int NAVE = 7, CHOIR = 3;
const float XN0 = -NW, XN1 = -NW - NAVE * BL;  // nave from the crossing to the towers
const float XC0 = NW, XC1 = NW + CHOIR * BL;   // choir from the crossing to the apse centre
const float XF = XN1 - 9.6f;                   // west front, wall axis
const float ZT = NW + 2 * AW;                  // transept end wall axis

const float yCap = 9.4f;     // arcade springing
const float yTri = 16.4f;    // triforium floor
const float yTri1 = 21.4f;   // triforium ceiling
const float yClr = 22.2f;    // clerestory sill
const float ySpr = 27.6f;    // high vault springing
const float yBoss = 38.55f;  // high vault crown
const float yTop = 40.6f;    // wall head
const float yRidge = 54.6f;
const float yAisle = 16.0f;  // aisle wall head

const float WI = NW - 0.75f, WO = NW + 0.75f;          // main wall faces
const float AI = NW + AW - 0.6f, AO = NW + AW + 0.6f;  // aisle wall faces
}

enum Stage {
  S_BASE,
  S_LOW,
  S_ARC,
  S_AVAULT,
  S_TRI,
  S_CLR,
  S_BUT,
  S_FLY,
  S_TOP,
  S_ROOF,
  S_RIB,
  S_WEB,
  S_GLASS,
  S_FLOOR,
  S_FIT
};
// laying times for a stage; zone 0 = apse, 1 = west front
void when(Builder& b, Stage s, float zone, float y0, float y1);

struct Profiles {
  Profile arcIn, arcOut, diag, trans, wallRib, aisleRib, aisleDiag, string, cornice, coping, bar0, bar1, bar2, jamb,
      pier, apsePier, apseBundle, crossPier, respond, bundle, rail, great, square, oct, sill;
};
const Profiles& prof();

struct Opening {
  float u;
  Arc2 arc;
  float sill;
  float off;
  bool round = false;
  float vc = 0, r = 0;
};
void cutSpans(float u0, float u1, const std::vector<Opening>& o, float v, Builder::Spans& s);

// Carving
void crocket(Builder& b, f3 p, f3 out, f3 up, float size);
void leafRing(Builder& b, f3 c, const Profile& P, float off, float y, int count, float size);
void capital(Builder& b, f3 at, const Profile& P, float y0, float h, float leaf, int leaves);
void pierBase(Builder& b, f3 at, const Profile& P, float y0, float h);
void drums(Builder& b, f3 at, const Profile& P, float y0, float y1, float h);
void smallColumn(Builder& b, f3 base, float r, float y1, bool leaves = true);
void pinnacle(Builder& b, f3 base, float w, float bodyH, float spireH);
void gargoyle(Builder& b, f3 at, f3 out);
void balustrade(Builder& b, f3 a, f3 c, f3 out, float h);

// Openwork
void tracery(Builder& b, float u, const Arc2& A, float sill, float z, int depth, int level = 0);
void circleBar(Builder& b, const Profile& P, f2 c, float r, float z, float stone);
void lineBar(Builder& b, const Profile& P, f2 p, f2 q, float z, float stone);
void foils(Builder& b, const Profile& P, f2 c, float r, int n, float phase, float z);
std::vector<f2> archOutline(float u, const Arc2& A, float sill, int n = 14);

void openingFrame(Builder& b, const Profile& P, float u, const Arc2& A, float sill, float z, float stone);
void pane(Builder& b, float u, const Arc2& A, float sill, float z, int tex, float open);
void roundPane(Builder& b, f2 c, float r, float z, int tex, float open);
void unionArcs(Builder& b, const Profile& P, const std::vector<Disc>& C, const std::function<bool(f2)>& keep, float z);
void cuspedHead(Builder& b, const Profile& P, float u, const Arc2& A, float z);
void arcBar(Builder& b, const Profile& P, f2 c, float r, float a0, float a1, float z, float stone);
// cut: the arch that opens into it
void gable(Builder& b, f3 left, f3 right, float rise, float w0, float w1, float leaf, const Arc2* cut = nullptr,
           float cutOff = 0, float cutU = 0);
void stringCourse(Builder& b, const Profile& P, float x0, float x1, float y, float z, float dir);

// Vaults over any polygon
struct VaultEdge {
  float stilt = 0, crown = 0;
  const Profile* rib = nullptr;
  float depth = 0.5f;
  bool skin = true;
};
struct VaultSpec {
  std::vector<f3> c = std::vector<f3>(4);
  float y0;
  float boss;
  std::vector<VaultEdge> e = std::vector<VaultEdge>(4);
  std::vector<bool> noDiag;
  const Profile* diag;
  float diagDepth;
  float thick = 0.24f;
  float bossR = 0.42f;
  float course = 0.27f, block = 0.55f;
  f3 centre;
  bool ownCentre = false;
};
void ribVault(Builder& b, const VaultSpec& v, float zone, Stage ribs, Stage webs);

// Parts of the building, in a frame with x along the wall and z outwards from the vessel axis
struct BayOpt {
  float L = plan::BL;
  float zone = 0;
  bool groundWindow = false;
  bool pier = true;
  int tex = 0;
  bool narrow = false;
  bool parapet = true;
};
void mainPier(Builder& b, float zone, const Profile& P, const Profile& shafts);
void sideBay(Builder& b, const BayOpt& o);
void aisleBay(Builder& b, const BayOpt& o);
void buttress(Builder& b, float zone, bool flyers = true, float halfWidth = .88f);
void flyers(Builder& b, float zone, float halfWidth = .31f);
void wallShafts(Builder& b, float zone, float y0, const Profile& P);
void highBay(Builder& b, float L, float zone);
void highRib(Builder& b, float zone);
void roofBay(Builder& b, float L, float zone, bool gable = false);

// Figures (carve.cpp)
const Mesh& statue(int kind, bool fine);  // about 1.8 tall, faces +z
const Mesh& lion();
void placeStatue(Builder& b, f3 at, f3 face, float height, int kind, bool fine);
const int STATUES = 8;
void person(Builder& b, f3 at, f3 face, float height, int kind);  // hooded pilgrims; kind 4 kneels
int labyrinthRings();
float figure(f3 p, int kind, int* part = nullptr);  // distance to the carved figure; part tells which piece is nearest
enum Part { F_NONE, F_ROBE, F_MANTLE, F_SLEEVE, F_SKIN, F_HAIR, F_CROWN, F_VEIL, F_ATTR, F_FOOT, F_HALO };

// Slots of the glass texture array
enum Glass {
  G_CLERE = 0,
  G_AISLE = 8,
  G_APSE = 14,
  G_LANCET = 21,
  G_CHAPEL = 25,
  G_TOWER = 28,
  G_ROSE_T = 30,
  G_ROSE_W = 32,
  G_COUNT = 33
};
void paintGlass(int w, int h, std::vector<std::vector<uint8_t>>& out);

struct Jobs {
  std::vector<std::pair<std::string, std::function<void(Builder&)>>> list;
  void add(const std::string& n, std::function<void(Builder&)> f) { list.push_back({n, f}); }
};
float zoneOf(float x);
Xf frameAt(f3 o, f3 x, f3 z);
void floorBay(Builder& b, float x0, float x1, float z0, float z1, float zone, int pattern);
void eastEnd(Jobs& J);
void westFront(Jobs& J);
void fittings(Jobs& J);
void site(Jobs& J);
void yard(Jobs& J);
float groundAt(float x, float z);

void buildCathedral(Scene& s, const std::string& only = "");
