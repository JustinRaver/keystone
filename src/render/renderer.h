#pragma once
#import <Metal/Metal.h>
#import <MetalFX/MetalFX.h>
#include "../core/kit.h"
#include "../core/timeline.h"
#include "../physics/flow.h"
#include "dust.h"
#include "shared.h"
#include "../audio/audio.h"
#include <memory>
#include <map>
#include <mutex>
#include <atomic>
#include <string>
#include <vector>

struct View {
  f3 eye = v3(0, 1.7f, 0), at = v3(1, 1.7f, 0);
  float fov = 60;  // vertical, degrees
  float roll = 0;
  float lens = 0, focus = 10;
};
struct Weather {
  float hour = 10, day = 172;  // sun time and day of the year
  float azimuthOffset = 0;     // the building is not exactly east-west
  float cloud = 0.35f, cloudTime = 0, haze = 0.15f, storm = 0, flash = 0, wet = 0;
  float candles = 0;           // 0..1
  float dust = 1;              // dust in the air of the building
  float season = 0, snow = 0;  // 1: autumn leaves; 1: white roofs
};
// lights, bounces: rays from each first surface to the windows and into the room
struct Quality {
  int spp = 1;
  bool accum = false;
  int fogPasses = 1;
  float cacheRate = .08f, cacheN = 64;
  int lights = 1, bounces = 1;
};

class Renderer {
 public:
  Renderer(id<MTLDevice> d, NSString* libPath, bool fineSky = false);
  // Puts the triangles of the scene into the order of the work and reads them there: the scene must live longer
  void setScene(Scene& s);
  void setGlass(int w, int h, int slices, const std::vector<std::vector<uint8_t>>& rgba);
  std::unique_ptr<Order> order;
  Stand stand;  // set before encode()
  void resize(int inW, int inH, int outW, int outH, bool denoise);
  // Encodes one frame. The result is in outTex() (BGRA8 or RGB10A2).
  void encode(id<MTLCommandBuffer> cb, const View& v, const Weather& w, const Quality& q, float time, bool cut);
  void readPixels(std::vector<uint8_t>& bgra);
  bool savePNG(const std::string& path);
  id<MTLTexture> outTex() const { return shown; }
  id<MTLDevice> dev;
  id<MTLCommandQueue> queue;
  float neutral = .42f;  // how far the eye adapts to the colour of the light
  // 1: stone like smoke, with the forces in it; the lines have run down to lineFront
  float xray = 0, lineFront = -100, lineGain = 1, sliceX = 0, sliceW = 1e4f, sliceRest = 1;
  // the church at rest; the part between x0 and x1 can be left out
  void setNetwork(const std::vector<Strut>& s, float x0, float x1);
  // the forces of a part that moves, for the next frame
  void setLive(const std::vector<Strut>& s);
  // The stones of a part of the church can move by themselves. in: for each place of the order 1: moves (its transform
  // is in stand.movers), 2: leaves, 3: a pane of glass
  void setPart(const std::vector<uint8_t>& in, const std::vector<uint32_t>& windows, float x0, float x1);
  void setPane(int k, bool whole) { pane[k].whole = whole; }
  int resting = 0;  // groups of moving stones that kept their structure in the last picture
  // the structures of the moving stones are built from nothing for the next picture, for tests
  void buildNew() { group.clear(); }
  // The sound made visible: ripples leave one source and run along its traced paths. Only for the church at rest
  // run: metres since the tone began
  struct Ripple {
    float run, power, pitch;
    uint first;
  };
  std::vector<Ripple> ripples;
  float rippleGain = .8f;
  f3 rippleSrc = v3(0, 0, 0), rippleFace = v3(1, 0, 0);
  id<MTLComputePipelineState> pso(NSString* n);
  // dusty: the air of the fall is shown
  bool partFree = false;
  std::unique_ptr<Dust> dust;
  bool dusty = false;
  bool wholeSky = false;  // offline: draw the full sky for every frame
  // The share of the sky and of the light between the walls that each picture renews. Less than 1 on small chips
  float fresh = 1;
  float exposure = 1, exposureBias = 0;
  bool autoExposure = true, holdBalance = false;
  float adapt = 0.08f;
  int sinceCut = 0;
  PostU post{};
  FrameU U{};
  // after a jump in time or place
  void resetLight() {
    lit.gridReady = false;
    lit.clear = true;
    heldN = 0;
    ready = false;
    soon.scene = -1;
  }
  // The next scene of a film: its light is made ready in small parts, beside the pictures of the present one. Call
  // expect() before each encode(); at the cut arrive() puts this light in place, or starts from nothing and says no if
  // there was not enough time
  void expect(int scene, const View& v, const Weather& w, float bias);
  bool arrive(int scene);
  // the last picture stays and gives way to the next ones, because the first ones after a restart are noisy. follow:
  // the camera moves on in it, only just before resize(), which gives the next depth a new texture
  void hold(int pictures, bool follow);
  f3 balance = v3(1, 1, 1);
  // Words in the sky, behind all that stands or flies. The sheet has colours that are already multiplied by their
  // cover; it belongs to one size of the picture and begins at x, y
  float words = 0;
  bool wantsWords() const { return !wordsT || wordsW != ow || wordsH != oh; }
  void setWords(const std::vector<uint8_t>& rgba, int x, int y, int w, int h);
  int width() const { return ow; }
  int height() const { return oh; }
  size_t triangles = 0, moving = 0;
  void bench();
  // roomy: the ray structures of the finished church stay in memory, 2.6 GB. Without them a jump out of a film into the
  // finished church takes a moment longer
  bool roomy;
  void prepare();  // builds what will be needed, ahead of time
  // After prepare(): the triangles of the land and the town leave the memory, 1.5 GB. Only their structures stay
  void shedLand();
  // the answers come one or two pictures later
  void feel(id<MTLCommandBuffer> cb, const std::vector<Feeler>& q);
  std::vector<Feeler> felt() {
    std::lock_guard<std::mutex> g(foundM);
    return found;
  }
  Echo hear(f3 source, f3 facing, float narrow, f3 ear, f3 look, int rays);  // traces sound through what stands now
  // The same in small parts for the app: all rays go some reflections further with each picture. Few rays with all
  // their reflections would hold up the next picture
  struct Ears {
    f3 src, face, ear, left;
    float narrow;
    int rays, at = 0;
    id<MTLBuffer> hist, way;
    bool done() const { return at >= 340; }
  };
  Ears listen(f3 source, f3 facing, float narrow, f3 ear, f3 look, int rays);
  void listenMore(id<MTLCommandBuffer> cb, std::vector<Ears>& e, int steps);
  static Echo heard(const Ears& e);
  // milliseconds for each pass of the last profiled frame
  bool profile = false;
  std::vector<std::pair<std::string, double>> passes;
  std::atomic<float> pathTime{4};   // the milliseconds in it that depend on the inner size
  std::atomic<float> renewTime{0};  // and those that depend on fresh, in the mean
  // 0: behind a cloud
  f3 sunDirection(const Weather& w) const;
  float sunSeen() const { return lit.shadeNow; }

 private:
  id<MTLTexture> tex(MTLPixelFormat f, int w, int h, MTLTextureUsage extra = 0, int mips = 1);
  id<MTLAccelerationStructure> build(id<MTLCommandBuffer> cb, MTLAccelerationStructureDescriptor* d);
  struct Mesh {
    id<MTLBuffer> pos, idx, prim;
  };
  MTLAccelerationStructureTriangleGeometryDescriptor* triangles3(const Mesh& from, uint32_t first, uint32_t count);
  void placeAll(id<MTLCommandBuffer> cb, NSArray<id<MTLAccelerationStructure>>* a, const std::vector<int>& mask,
                const std::vector<uint>& ids);
  void raise(id<MTLCommandBuffer> cb, bool cut);  // the ray structure for the present state of the work
  id<MTLAccelerationStructure> compact(MTLAccelerationStructureDescriptor* d);
  // Everything that belongs to one state of the light: the sky, what each window and candle gives to each part of the
  // building, and the light stored on its surfaces
  struct Light {
    id<MTLTexture> sky;
    id<MTLBuffer> sh, shade, cdf, vis, cache;
    Weather drawn;
    int parts = 8;
    uint32_t turn = 0;
    float due = 0;
    bool skyReady = false, gridReady = false, clear = true;
    float out = 0, in = 0, shadeNow = 1, shadeAt = 0;
  };
  // ready: this light was prepared before the cut
  Light lit, makeLight();
  bool ready = false;
  // the next scene of a film, with a small picture of it
  struct Soon {
    Light light;
    int scene = -1, step = 0;
    bool asked = false;
    float eye = 1, bias = 0;
    View view;
    Weather weather;
    id<MTLCommandBuffer> sky;
    id<MTLTexture> color, depth, rest, mean, tile, air[2];
    id<MTLBuffer> meter;
  } soon;
  void warm(id<MTLCommandBuffer> cb, float time);
  void look(const View& v);
  void shine(const Weather& w, float time, bool cut);
  void sky(id<MTLCommandBuffer> cb, const Weather& w);
  void bindScene(id<MTLComputeCommandEncoder> c);
  id<MTLComputeCommandEncoder> pass(id<MTLCommandBuffer> cb, id<MTLComputeCommandEncoder> before, const char* name);
  id<MTLAccelerationStructureCommandEncoder> structures(id<MTLCommandBuffer> cb, const char* name);
  int mark(const char* name);
  id<MTLFence> apart;
  id<MTLResidencySet> near;
  id<MTLCounterSampleBuffer> stamps;
  int nStamp = 0;
  std::vector<std::string> stampName;
  void run(id<MTLComputeCommandEncoder> e, id<MTLComputePipelineState> p, int w, int h, int d = 1);
  // one group of n threads that share memory: each adds up one row
  void rows(id<MTLComputeCommandEncoder> e, id<MTLComputePipelineState> p, int n, int bytes);

  struct Pane {
    uint32_t window;
    id<MTLAccelerationStructure> as;
    bool whole;
  };
  std::vector<Pane> pane;
  std::vector<uint8_t> inPart;
  float partX0 = 0, partX1 = 0;
  NSMutableArray<id<MTLAccelerationStructure>>* rest;
  std::vector<int> restMask;
  id<MTLBuffer> feelB[3];
  std::vector<Feeler> found;
  std::mutex foundM;
  void settle();
  void nothingMoves();
  uint32_t full(size_t zone) const {  // the number of its parts when the church is finished
    const Order::Zone& q = order->zones[zone];
    return q.group > 4 ? 0 : (uint32_t)q.cut.size() - 1;
  }
  void moveAll(id<MTLCommandBuffer> cb, NSMutableArray* a, std::vector<int>& mask, std::vector<uint>& ids, bool cut);
  void drawRipples(id<MTLCommandBuffer> cb, float scale);
  id<MTLBuffer> hopB;
  f3 hopSrc = v3(1e9f, 0, 0);
  id<MTLRenderPipelineState> ripplePso;
  void drawLines(id<MTLCommandBuffer> cb, float scale);
  id<MTLRenderPipelineState> linePso;
  id<MTLBuffer> netB, liveB[3];
  uint netRest = 0, netAll = 0, nLive = 0;
  bool live = false;
  // the sky map
  id<MTLLibrary> lib;
  const int SKW, SKH, skySteps;
  NSMutableDictionary<NSString*, id<MTLComputePipelineState>>* psos;
  Scene* scene = nullptr;
  Mesh works;  // the triangles of all stones that are laid
  Mesh share(size_t corners, size_t tris);
  id<MTLBuffer> winB, candleB, instB, dynB, chipB;
  id<MTLTexture> fogT[2], fogSumT, litT, tileT;
  id<MTLAccelerationStructure> tlas;
  struct Group {
    id<MTLAccelerationStructure> as;
    uint32_t turn = 0;
    size_t from = 0, n = 0;
    bool built = false;
  };
  std::map<uint64_t, Group> group;
  uint32_t groups = 0;
  std::vector<Mover> lastMovers;
  id<MTLBuffer> tlasScratch, moveScratch, movePos, movePrim, dynRing[3], instRing[3];
  size_t moveCap = 0;
  bool showsAll = false;
  // What stands of each zone. key: zone, first run, number of runs
  std::map<uint64_t, id<MTLAccelerationStructure>> parts;
  static uint64_t key(size_t zone, uint32_t from, uint32_t runs) { return (uint64_t)zone << 32 | from << 16 | runs; }
  NSMutableArray<id<MTLAccelerationStructure>>* land;  // what stood there before the work
  std::vector<Candle> candles;
  std::vector<float> winT;
  std::vector<f3> winAt;
  NSMutableArray<id<MTLAccelerationStructure>>* blas;
  id<MTLTexture> transT, multiT, noiseT, glassT, wordsT, wordsSeen;
  int wordsW = 0, wordsH = 0;
  id<MTLBuffer> meterB[3];
  id<MTLTexture> color, depth, motion, depthWas, comeT, albT, specT, normT, roughT, hitD, clearT, nearT, chipT, acc,
      upscaled, shown, bloomT[8], bloomU[8];
  id<MTLTexture> raw, held, heldDepth;
  HoldU heldU{};
  int heldN = 0, heldK = 0;
  void makeShown();
  id<MTLFXTemporalDenoisedScaler> fx;
  int iw = 0, ih = 0, ow = 0, oh = 0;
  bool useFX = false;
  uint32_t frameNo = 0, accN = 0;
  simd_float4x4 prevVP;
  bool havePrev = false;
  int nWin = 0, nCandle = 0;
  std::vector<GpuWindow> wins;
};
