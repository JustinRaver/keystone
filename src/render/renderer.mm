#import "renderer.h"
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

struct SkyU {
  simd_float3 sun, moon;
  float cloud, cloudTime, haze, moonPhase;
  float storm, flash;
  uint steps, turn, fast, pad[3];
  simd_float3 viewX, viewY, viewZ;
};

static const int SOON_W = 240, SOON_H = 135;  // the small picture of the next scene
static float eyeFor(float light) { return 0.20f / powf(std::max(light, 1e-5f), 0.86f); }  // how wide the eye opens

Renderer::Renderer(id<MTLDevice> d, NSString* libPath, bool fine)
    : dev(d),
      roomy(d.recommendedMaxWorkingSetSize > 16e9),
      SKW(fine ? 4096 : 2560),
      SKH(fine ? 1536 : 960),
      skySteps(fine ? 96 : 40) {
  queue = [d newCommandQueueWithMaxCommandBufferCount:16];
  NSError* e = nil;
  lib = [d newLibraryWithURL:[NSURL fileURLWithPath:libPath] error:&e];
  if (!lib) {
    NSLog(@"Shaders not found: %@", e);
    exit(1);
  }
  psos = [NSMutableDictionary new];
  blas = [NSMutableArray new];
  transT = tex(MTLPixelFormatRGBA32Float, 256, 64);
  multiT = tex(MTLPixelFormatRGBA32Float, 32, 32);
  MTLTextureDescriptor* t3 = [MTLTextureDescriptor new];
  t3.textureType = MTLTextureType3D;
  t3.width = t3.height = t3.depth = 128;
  t3.pixelFormat = MTLPixelFormatRGBA8Unorm;
  t3.mipmapLevelCount = 8;
  t3.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
  t3.storageMode = MTLStorageModePrivate;
  noiseT = [d newTextureWithDescriptor:t3];
  for (auto& m : meterB) {
    m = [d newBufferWithLength:32 options:MTLResourceStorageModeShared];
    memset(m.contents, 0, 32);
  }
  id<MTLCommandBuffer> cb = [queue commandBuffer];
  id<MTLComputeCommandEncoder> c = [cb computeCommandEncoder];
  [c setTexture:transT atIndex:0];
  run(c, pso(@"transLUT"), 256, 64);
  [c setTexture:transT atIndex:0];
  [c setTexture:multiT atIndex:1];
  run(c, pso(@"multiLUT"), 32, 32);
  [c setTexture:noiseT atIndex:0];
  run(c, pso(@"noiseTex"), 128, 128, 128);
  [c endEncoding];
  id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder];
  [b generateMipmapsForTexture:noiseT];
  [b endEncoding];
  [cb commit];
  [cb waitUntilCompleted];
  post.bloom = 0.045f;
  post.vignette = 0.35f;
  post.grain = 0.018f;
  post.contrast = 1.28f;
  post.saturation = 1.32f;
  post.fade = 1;
  post.warmth = 0;
  post.sharpen = 0.12f;
  post.balance = v3(1, 1, 1);
  post.shoulder = 0.9f;
  MTLTextureDescriptor* f = [MTLTextureDescriptor new];
  f.textureType = MTLTextureType3D;
  f.width = FOG_W;
  f.height = FOG_H;
  f.depth = FOG_D;
  f.pixelFormat = MTLPixelFormatRGBA16Float;
  f.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
  f.storageMode = MTLStorageModePrivate;
  for (__strong id<MTLTexture>* t : {&fogT[0], &fogT[1], &fogSumT, &soon.air[0], &soon.air[1]})
    *t = [d newTextureWithDescriptor:f];
  tileT = tex(MTLPixelFormatR32Float, FOG_W, FOG_H);
  soon.tile = tex(MTLPixelFormatR32Float, FOG_W, FOG_H);
  soon.color = tex(MTLPixelFormatRGBA16Float, SOON_W, SOON_H);
  soon.rest = tex(MTLPixelFormatRGBA16Float, SOON_W, SOON_H);
  soon.depth = tex(MTLPixelFormatR32Float, SOON_W, SOON_H);
  soon.mean = tex(MTLPixelFormatRGBA32Float, SOON_W, SOON_H);
  soon.meter = [d newBufferWithLength:32 options:MTLResourceStorageModeShared];
  dynB = [d newBufferWithLength:sizeof(GpuDyn) options:MTLResourceStorageModeShared];
}
Renderer::Light Renderer::makeLight() {
  Light l;
  l.sky = tex(MTLPixelFormatRGBA16Float, SKW, SKH);
  l.sh = [dev newBufferWithLength:sizeof(simd_float3) * 28 options:MTLResourceStorageModeShared];
  l.shade = [dev newBufferWithLength:16 options:MTLResourceStorageModeShared];
  *(float*)l.shade.contents = 1;
  l.cache = [dev newBufferWithLength:(size_t)CACHE_X * CACHE_Y * CACHE_Z * 6 * 8 options:MTLResourceStorageModePrivate];
  const size_t cells = (size_t)GRID_X * GRID_Y * GRID_Z * std::max(1, nWin + nCandle) * 4;
  l.cdf = [dev newBufferWithLength:cells options:MTLResourceStorageModePrivate];
  l.vis = [dev newBufferWithLength:cells options:MTLResourceStorageModePrivate];
  return l;
}
id<MTLComputePipelineState> Renderer::pso(NSString* n) {
  id<MTLComputePipelineState> p = psos[n];
  if (p) return p;
  NSError* e = nil;
  id<MTLFunction> f = [lib newFunctionWithName:n];
  if (!f) {
    NSLog(@"No shader %@", n);
    exit(1);
  }
  p = [dev newComputePipelineStateWithFunction:f error:&e];
  if (!p) {
    NSLog(@"Pipeline %@: %@", n, e);
    exit(1);
  }
  psos[n] = p;
  return p;
}
id<MTLTexture> Renderer::tex(MTLPixelFormat f, int w, int h, MTLTextureUsage extra, int mips) {
  MTLTextureDescriptor* t = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:f width:w height:h mipmapped:NO];
  t.mipmapLevelCount = mips;
  t.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite | extra;
  t.storageMode = MTLStorageModePrivate;
  return [dev newTextureWithDescriptor:t];
}
void Renderer::run(id<MTLComputeCommandEncoder> e, id<MTLComputePipelineState> p, int w, int h, int d) {
  [e setComputePipelineState:p];
  MTLSize g = d > 1 ? MTLSizeMake(4, 4, 4) : (w == 1 && h == 1) ? MTLSizeMake(1, 1, 1) : MTLSizeMake(8, 8, 1);
  [e dispatchThreads:MTLSizeMake(w, h, d) threadsPerThreadgroup:g];
}
void Renderer::rows(id<MTLComputeCommandEncoder> e, id<MTLComputePipelineState> p, int n, int bytes) {
  [e setComputePipelineState:p];
  [e setThreadgroupMemoryLength:(n * bytes + 15) / 16 * 16 atIndex:0];
  [e dispatchThreadgroups:MTLSizeMake(1, 1, 1) threadsPerThreadgroup:MTLSizeMake(n, 1, 1)];
}
id<MTLAccelerationStructure> Renderer::build(id<MTLCommandBuffer> cb, MTLAccelerationStructureDescriptor* d) {
  MTLAccelerationStructureSizes s = [dev accelerationStructureSizesWithDescriptor:d];
  id<MTLAccelerationStructure> a = [dev newAccelerationStructureWithSize:s.accelerationStructureSize];
  id<MTLBuffer> sc = [dev newBufferWithLength:std::max<NSUInteger>(s.buildScratchBufferSize, 16)
                                      options:MTLResourceStorageModePrivate];
  id<MTLAccelerationStructureCommandEncoder> e = [cb accelerationStructureCommandEncoder];
  [e buildAccelerationStructure:a descriptor:d scratchBuffer:sc scratchBufferOffset:0];
  [e endEncoding];
  return a;
}
id<MTLAccelerationStructure> Renderer::compact(MTLAccelerationStructureDescriptor* d) {
  // a finished structure in half the memory
  id<MTLAccelerationStructure> c;
  @autoreleasepool {
    id<MTLCommandBuffer> cb = [queue commandBuffer];
    id<MTLAccelerationStructure> a = build(cb, d);
    id<MTLBuffer> size = [dev newBufferWithLength:8 options:MTLResourceStorageModeShared];
    id<MTLAccelerationStructureCommandEncoder> e = [cb accelerationStructureCommandEncoder];
    [e writeCompactedAccelerationStructureSize:a toBuffer:size offset:0 sizeDataType:MTLDataTypeULong];
    [e endEncoding];
    [cb commit];
    [cb waitUntilCompleted];
    if (cb.error) NSLog(@"Building the ray structure failed: %@", cb.error);
    c = [dev newAccelerationStructureWithSize:*(uint64_t*)size.contents];
    cb = [queue commandBuffer];
    e = [cb accelerationStructureCommandEncoder];
    [e copyAndCompactAccelerationStructure:a toAccelerationStructure:c];
    [e endEncoding];
    [cb commit];
    [cb waitUntilCompleted];
  }
  return c;
}
// a structure for fast rays
static MTLPrimitiveAccelerationStructureDescriptor* solid(NSArray* geometry) {
  MTLPrimitiveAccelerationStructureDescriptor* p = [MTLPrimitiveAccelerationStructureDescriptor descriptor];
  p.geometryDescriptors = geometry;
  p.usage = MTLAccelerationStructureUsagePreferFastIntersection;
  return p;
}
MTLAccelerationStructureTriangleGeometryDescriptor* Renderer::triangles3(const Mesh& from, uint32_t first,
                                                                         uint32_t count) {
  MTLAccelerationStructureTriangleGeometryDescriptor* d =
      [MTLAccelerationStructureTriangleGeometryDescriptor descriptor];
  d.vertexBuffer = from.pos;
  d.vertexStride = 12;
  d.vertexFormat = MTLAttributeFormatFloat3;
  d.indexBuffer = from.idx;
  d.indexBufferOffset = first * 12ull;
  d.indexType = MTLIndexTypeUInt32;
  d.triangleCount = count;
  d.opaque = YES;
  d.primitiveDataBuffer = from.prim;
  d.primitiveDataBufferOffset = first * 16ull;
  d.primitiveDataStride = 16;
  d.primitiveDataElementSize = 16;
  return d;
}
void Renderer::placeAll(id<MTLCommandBuffer> cb, NSArray<id<MTLAccelerationStructure>>* a, const std::vector<int>& mask,
                        const std::vector<uint>& ids) {
  size_t n = a.count;
  __strong id<MTLBuffer>& ib = instRing[frameNo % 3];
  size_t need = std::max<size_t>(1, n) * sizeof(MTLAccelerationStructureUserIDInstanceDescriptor);
  if (ib.length < need) ib = [dev newBufferWithLength:need * 2 options:MTLResourceStorageModeShared];
  auto* d = (MTLAccelerationStructureUserIDInstanceDescriptor*)ib.contents;
  memset(d, 0, need);
  for (size_t i = 0; i < n; i++) {
    d[i].transformationMatrix.columns[0] = MTLPackedFloat3Make(1, 0, 0);
    d[i].transformationMatrix.columns[1] = MTLPackedFloat3Make(0, 1, 0);
    d[i].transformationMatrix.columns[2] = MTLPackedFloat3Make(0, 0, 1);
    d[i].mask = mask[i];
    d[i].options = MTLAccelerationStructureInstanceOptionOpaque;
    d[i].accelerationStructureIndex = (uint32_t)i;
    d[i].userID = ids[i];
  }
  MTLInstanceAccelerationStructureDescriptor* t = [MTLInstanceAccelerationStructureDescriptor descriptor];
  t.instancedAccelerationStructures = a;
  t.instanceCount = n;
  t.instanceDescriptorBuffer = ib;
  t.instanceDescriptorType = MTLAccelerationStructureInstanceDescriptorTypeUserID;
  t.instanceDescriptorStride = sizeof(MTLAccelerationStructureUserIDInstanceDescriptor);
  MTLAccelerationStructureSizes z = [dev accelerationStructureSizesWithDescriptor:t];
  if (tlas.size < z.accelerationStructureSize)
    tlas = [dev newAccelerationStructureWithSize:z.accelerationStructureSize * 2];
  if (tlasScratch.length < z.buildScratchBufferSize)
    tlasScratch = [dev newBufferWithLength:z.buildScratchBufferSize * 2 options:MTLResourceStorageModePrivate];
  id<MTLAccelerationStructureCommandEncoder> e = structures(cb, "top level");
  for (id<MTLAccelerationStructure> q in a) [e useResource:q usage:MTLResourceUsageRead];
  [e buildAccelerationStructure:tlas descriptor:t scratchBuffer:tlasScratch scratchBufferOffset:0];
  [e endEncoding];
  blas = [a mutableCopy];
}
void Renderer::settle() {
  // The land and the town never move: after this the GPU needs their structures only. Boxes are stored relative to
  // their structure, so the wide land must not share one with the building
  if (land) return;
  land = [NSMutableArray new];
  const Mesh all = share(scene->pos.size(), triangles);
  const Order& o = *order;
  for (const Order::Zone& q : o.zones)
    if (q.old) [land addObject:compact(solid(@[ triangles3(all, o.tri[q.s0], o.tri[q.s0 + q.n] - o.tri[q.s0]) ]))];
}
void Renderer::prepare() {
  settle();
  const Order& o = *order;
  for (size_t z = 0; roomy && z < o.zones.size(); z++) {
    const Order::Zone& q = o.zones[z];
    const uint32_t n = o.tri[q.s0 + q.n] - o.tri[q.s0];
    if (q.old || !n || !full(z)) continue;
    auto& a = parts[key(z, 0, full(z))];
    if (!a) a = compact(solid(@[ triangles3(works, o.tri[q.s0], n) ]));
  }
  soon.light = makeLight();
  if (near) [queue removeResidencySet:near];
  NSError* e = nil;
  near = [dev newResidencySetWithDescriptor:[MTLResidencySetDescriptor new] error:&e];
  if (!near) {
    NSLog(@"The church cannot stay in memory: %@", e);
    return;
  }
  for (id<MTLAccelerationStructure> a in land) [near addAllocation:a];
  for (auto& p : parts) [near addAllocation:p.second];
  for (id<MTLAllocation> a : {(id<MTLAllocation>)soon.light.sky, (id<MTLAllocation>)soon.light.cdf,
                              (id<MTLAllocation>)soon.light.vis, (id<MTLAllocation>)soon.light.cache})
    [near addAllocation:a];
  // the first use of so much memory would cost several pictures, at the moment when the church is complete
  [near commit];
  [near requestResidency];
  [queue addResidencySet:near];
}
void Renderer::setPart(const std::vector<uint8_t>& in, const std::vector<uint32_t>& windows, float x0, float x1) {
  inPart = in;
  partX0 = x0;
  partX1 = x1;
  rest = nil;
  pane.clear();
  for (uint32_t w : windows) pane.push_back({w, nil, true});
}
void Renderer::nothingMoves() {
  movePos = movePrim = moveScratch = nil;
  moveCap = 0;
  for (auto& d : dynRing) d = nil;
  group.clear();
  lastMovers.clear();
}
void Renderer::moveAll(id<MTLCommandBuffer> cb, NSMutableArray* A, std::vector<int>& mask, std::vector<uint>& ids,
                       bool cut) {
  const Order& o = *order;
  size_t m = stand.movers.size();
  uint32_t n = 0;
  // the title needs a hundred times as much memory as the work
  auto fits = [&](size_t has, size_t need) { return has >= need && !(cut && has > 8 * need); };
  if (m) {
    __strong id<MTLBuffer>& db = dynRing[frameNo % 3];
    if (db.length < m * sizeof(GpuDyn))
      db = [dev newBufferWithLength:m * sizeof(GpuDyn) * 3 / 2 options:MTLResourceStorageModeShared];
    dynB = db;
    if (const size_t most = stand.movers.capacity() * 16; partFree && (stand.jump || chipB.length < most)) {
      // the light of the chips begins anew
      if (chipB.length < most) chipB = [dev newBufferWithLength:most options:MTLResourceStorageModePrivate];
      id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder];
      [b fillBuffer:chipB range:NSMakeRange(0, chipB.length) value:0];
      [b endEncoding];
    }
    GpuDyn* D = (GpuDyn*)db.contents;
    const Mover* M = stand.movers.data();
    const Prim* P = scene->prim.data();
    const uint32_t* tri = o.tri.data();
    for (size_t i = 0; i < m; i++) {
      const uint32_t c = tri[M[i].place + 1] - tri[M[i].place];
      D[i].first = tri[M[i].place];
      D[i].out = n;
      n += stand.coarse && c == BLOCK ? FACES : c;
    }
    dispatch_apply(16, dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0), ^(size_t j) {
      for (size_t i = m * j / 16; i < m * (j + 1) / 16; i++) {
        D[i].now = M[i].now;
        D[i].home = simd_inverse(M[i].now);
        D[i].back = simd_mul(M[i].before, D[i].home);
        D[i].seed = P[D[i].first].meta >> 8;
      }
    });
    if (!fits(moveCap, n)) {
      moveCap = n * 5 / 4;
      movePos = [dev newBufferWithLength:moveCap * 36 options:MTLResourceStorageModePrivate];
      movePrim = [dev newBufferWithLength:moveCap * 16 options:MTLResourceStorageModePrivate];
    }
    // The same stones as in the last picture: their structure follows them, and is built again after 16 pictures, each
    // group in its turn. Everything else is built for each picture.
    // A structure stays as it is when nothing moved since it was built: before and after the fall, while it is stopped,
    // and for chips that lie on the floor
    std::vector<uint32_t> ends = stand.steady;
    ends.push_back((uint32_t)m);
    std::map<uint64_t, Group> keep;
    struct Work {
      MTLPrimitiveAccelerationStructureDescriptor* a;
      id<MTLAccelerationStructure> as;
      size_t scratch;
      bool follow, rests;
      uint first;
    };
    std::vector<Work> work;
    size_t need = 0;
    uint32_t from = 0;
    bool any = false;
    resting = 0;
    for (size_t k = 0; k < ends.size(); from = ends[k++]) {
      const bool steady = k + 1 < ends.size();
      uint32_t f = from < m ? D[from].out : n, t = (ends[k] < m ? D[ends[k]].out : n) - f;
      if (!t) continue;
      for (uint32_t i = from; i < ends[k]; i++) D[i].base = from;
      // a stone and its chips have the same place
      uint64_t key = steady ? (uint64_t)M[from].place << 32 | t : ~0ull;
      while (keep.count(key)) key++;
      Group g;
      if (auto was = group.find(key); was != group.end()) g = was->second;
      else g.turn = groups++;
      MTLAccelerationStructureTriangleGeometryDescriptor* d =
          [MTLAccelerationStructureTriangleGeometryDescriptor descriptor];
      d.vertexBuffer = movePos;
      d.vertexBufferOffset = (size_t)f * 36;
      d.vertexStride = 12;
      d.vertexFormat = MTLAttributeFormatFloat3;
      d.triangleCount = t;
      d.opaque = YES;
      d.primitiveDataBuffer = movePrim;
      d.primitiveDataBufferOffset = (size_t)f * 16;
      d.primitiveDataStride = 16;
      d.primitiveDataElementSize = 16;
      MTLPrimitiveAccelerationStructureDescriptor* a = [MTLPrimitiveAccelerationStructureDescriptor descriptor];
      a.geometryDescriptors = @[ d ];
      a.usage = MTLAccelerationStructureUsagePreferFastBuild | (steady ? MTLAccelerationStructureUsageRefit : 0);
      MTLAccelerationStructureSizes z = [dev accelerationStructureSizesWithDescriptor:a];
      bool follow = steady && !stand.jump && (frameNo + g.turn) % 16;
      if (g.as.size < z.accelerationStructureSize) {
        g.as = [dev newAccelerationStructureWithSize:z.accelerationStructureSize * (steady ? 1 : 5) / (steady ? 1 : 4)];
        follow = false;
        g.built = false;
      }
      const bool same = g.n == ends[k] - from && g.from + g.n <= lastMovers.size() &&
                        std::equal(M + from, M + ends[k], lastMovers.data() + g.from,
                                   [](const Mover& x, const Mover& y) {
                                     return x.place == y.place && !memcmp(&x.now, &y.now, sizeof x.now) &&
                                            !memcmp(&x.before, &y.before, sizeof x.before);
                                   }),
                 rests = same && g.built;
      g.from = from;
      g.n = ends[k] - from;
      if (rests) resting++;
      else {
        g.built = !follow;
        any = true;
      }
      keep[key] = g;
      work.push_back({a, g.as, need, follow, rests, from});
      if (!rests) need += (std::max(z.buildScratchBufferSize, z.refitScratchBufferSize) + 255) & ~255ull;
    }
    group.swap(keep);
    lastMovers = stand.movers;
    if (need && !fits(moveScratch.length, need))
      moveScratch = [dev newBufferWithLength:need * 5 / 4 options:MTLResourceStorageModePrivate];
    if (any) {
      struct {
        uint stones, tris;
      } q = {(uint)m, n};
      id<MTLComputeCommandEncoder> c = pass(cb, nil, "stones");
      [c setBytes:&q length:8 atIndex:0];
      id<MTLBuffer> B[] = {db, works.pos, works.idx, works.prim, movePos, movePrim};
      for (int i = 0; i < 6; i++) [c setBuffer:B[i] offset:0 atIndex:1 + i];
      id<MTLComputePipelineState> p = pso(@"moveStones");
      [c setComputePipelineState:p];
      [c dispatchThreads:MTLSizeMake(n, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)];
      [c endEncoding];
      id<MTLAccelerationStructureCommandEncoder> e = structures(cb, "structures");
      for (const Work& w : work)
        if (w.follow && !w.rests)
          [e refitAccelerationStructure:w.as
                             descriptor:w.a
                            destination:nil
                          scratchBuffer:moveScratch
                    scratchBufferOffset:w.scratch
                                options:MTLAccelerationStructureRefitOptionVertexData |
                                        MTLAccelerationStructureRefitOptionPerPrimitiveData];
        else if (!w.rests)
          [e buildAccelerationStructure:w.as descriptor:w.a scratchBuffer:moveScratch scratchBufferOffset:w.scratch];
      [e endEncoding];
    }
    for (const Work& w : work) {
      [A addObject:w.as];
      mask.push_back(MASK_SOLID);
      ids.push_back(INST_DYN + w.first);
    }
  }
  moving = n;
}
void Renderer::raise(id<MTLCommandBuffer> cb, bool cut) {
  const Order& o = *order;
  const bool part = stand.finished && partFree, all = stand.finished && !part;
  for (int i = 0; i < nWin; i++)
    ((GpuWindow*)winB.contents)[i].on = stand.finished || (stand.time >= winT[i] && above(stand.open, winAt[i]) < 0);
  for (int i = 0; i < nCandle; i++)
    ((GpuCandle*)candleB.contents)[i].power =
        part && candles[i].p.x > partX0 && candles[i].p.x < partX1
            ? 0
            : candles[i].power * (stand.finished                        ? 1
                                  : above(stand.open, candles[i].p) < 0 ? smooth(0, .006f, stand.time - candles[i].t)
                                                                        : 0);
  if (all && showsAll) return;
  showsAll = all;
  settle();
  // The standing part of a zone is a row of runs whose lengths are powers of two: each stone is built into few
  // structures over the whole work, and a finished zone is one structure
  struct Run {
    uint64_t key;
    uint32_t first, n;
    int kind;
  };
  std::vector<Run> stands;
  std::map<uint64_t, id<MTLAccelerationStructure>> keep;
  size_t missing = 0;
  for (size_t z = 0; z < o.zones.size(); z++) {
    const Order::Zone& q = o.zones[z];
    if (q.old || (part && (q.group < 1 || q.group > 3))) continue;  // these are in `rest`
    const uint32_t c = stand.finished ? full(z) : stand.parts[z];
    for (uint32_t runs = 64, from = 0; runs; runs >>= 1) {
      if (!(c & runs)) continue;
      const uint32_t f = o.tri[q.s0 + q.cut[from]], n = o.tri[q.s0 + q.cut[from + runs]] - f;
      const uint64_t k = key(z, from, runs);
      from += runs;
      if (!n) continue;
      if (auto was = parts.find(k); was != parts.end()) keep.insert(*was);
      else missing += n;
      stands.push_back({k, f, n, z == o.glass() ? MASK_GLASS : z == o.flames() ? MASK_FLAME : MASK_SOLID});
    }
  }
  if (roomy)
    for (auto& p : parts)
      if ((p.first & 0xffffffff) == full(p.first >> 32)) keep.insert(p);
  parts.swap(keep);
  keep.clear();
  if (all) stand.movers.clear(), stand.steady.clear();
  // after a jump the memory of the old scene must go before that of the new one comes
  if (stand.movers.empty() || missing > 4000000) nothingMoves();
  if (missing > 4000000) [blas removeAllObjects];
  NSMutableArray<id<MTLAccelerationStructure>>* A = [land mutableCopy];
  std::vector<int> mask(land.count, MASK_SOLID);
  std::vector<uint> ids(land.count, 0);
  auto add = [&](id<MTLAccelerationStructure> a, int kind) {
    [A addObject:a];
    mask.push_back(kind);
    ids.push_back(0);
  };
  for (const Run& r : stands) {
    auto& a = parts[r.key];
    if (!a) {
      MTLPrimitiveAccelerationStructureDescriptor* p = solid(@[ triangles3(works, r.first, r.n) ]);
      a = r.n > (cut && !roomy ? 20000 : 200000) ? compact(p) : build(cb, p);
    }
    add(a, r.kind);
  }
  if (part) {  // the church without the part, then the panes that are still whole
    if (!rest) {
      rest = [NSMutableArray new];
      restMask.clear();
      const int KIND[] = {MASK_SOLID, MASK_GLASS, MASK_FLAME};
      NSMutableArray* g[] = {[NSMutableArray new], [NSMutableArray new], [NSMutableArray new]};
      for (size_t z = 0; z < o.zones.size(); z++) {
        const Order::Zone& q = o.zones[z];
        if (q.old || (q.group != 0 && q.group != 4)) continue;
        for (uint32_t a = q.s0, e = q.s0 + q.n; a < e;) {
          uint32_t b = a;
          while (b < e && !inPart[b]) b++;
          if (b > a)
            [g[z == o.glass()    ? 1
               : z == o.flames() ? 2
                                 : 0] addObject:triangles3(works, o.tri[a], o.tri[b] - o.tri[a])];
          a = b + 1;
        }
      }
      for (int k = 0; k < 3; k++)
        if (g[k].count) {
          [rest addObject:compact(solid(g[k]))];
          restMask.push_back(KIND[k]);
        }
      const Order::Zone& q = o.zones[o.glass()];
      size_t k = 0;
      for (uint32_t a = q.s0; a < q.s0 + q.n && k < pane.size(); a++)
        if (inPart[a] == 3) pane[k++].as = compact(solid(@[ triangles3(works, o.tri[a], o.tri[a + 1] - o.tri[a]) ]));
    }
    for (size_t i = 0; i < restMask.size(); i++) add(rest[i], restMask[i]);
    for (Pane& p : pane) {
      ((GpuWindow*)winB.contents)[p.window].on = p.whole;
      if (p.whole) add(p.as, MASK_GLASS);
    }
  }
  moveAll(cb, A, mask, ids, cut);
  placeAll(cb, A, mask, ids);
  if (part) stand.jump = false;
}
void Renderer::shedLand() {
  const uint32_t e = order->end();
  if (!land || e == order->ord.size()) return;
  shed(scene->pos, scene->stones[order->ord[e]].v0);
  shed(scene->idx, order->tri[e] * 3ull);
  shed(scene->prim, order->tri[e]);
}
// the first corners and triangles of the scene, for the GPU
Renderer::Mesh Renderer::share(size_t corners, size_t tris) {
  auto part = [&](auto& row, size_t n) -> id<MTLBuffer> {
    if (!n) return nil;
    return [dev newBufferWithBytesNoCopy:row.data()
                                  length:row.get_allocator().bytes(n)
                                 options:MTLResourceStorageModeShared
                             deallocator:nil];
  };
  return {part(scene->pos, corners), part(scene->idx, tris * 3), part(scene->prim, tris)};
}
void Renderer::setScene(Scene& s) {
  order.reset(new Order(s));
  const Order& o = *order;
  arrange(s, o);
  scene = &s;
  triangles = s.idx.size() / 3;
  const uint32_t e = o.end();
  works = share(e < o.ord.size() ? s.stones[o.ord[e]].v0 : s.pos.size(), o.tri[e]);
  showsAll = false;
  land = rest = nil;
  partFree = false;
  parts.clear();
  candles = s.candles;
  winT.clear();
  winAt.clear();
  for (const Window& w : s.windows) {
    winT.push_back(w.t);
    winAt.push_back(w.o + (w.u + w.v) / 2);
  }
  instB = [dev newBufferWithLength:sizeof(GpuInst) * 4 options:MTLResourceStorageModeShared];
  nWin = (int)s.windows.size();
  wins.clear();
  for (const Window& w : s.windows) {
    GpuWindow g{};
    g.o = {w.o.x, w.o.y, w.o.z};
    g.u = {w.u.x, w.u.y, w.u.z};
    g.v = {w.v.x, w.v.y, w.v.z};
    g.n = {w.n.x, w.n.y, w.n.z};
    g.open = w.open;
    g.tex = w.tex;
    g.area = simd_length(simd_cross(w.u, w.v));
    g.on = 1;
    g.avg = {.3f, .25f, .35f};
    wins.push_back(g);
  }
  winB = [dev newBufferWithLength:std::max<size_t>(1, wins.size()) * sizeof(GpuWindow)
                          options:MTLResourceStorageModeShared];
  memcpy(winB.contents, wins.data(), wins.size() * sizeof(GpuWindow));
  nCandle = (int)s.candles.size();
  candleB = [dev newBufferWithLength:std::max<size_t>(1, s.candles.size()) * sizeof(GpuCandle)
                             options:MTLResourceStorageModeShared];
  lit = makeLight();
  for (int i = 0; i < nCandle; i++)
    ((GpuCandle*)candleB.contents)[i] = {{s.candles[i].p.x, s.candles[i].p.y, s.candles[i].p.z}, s.candles[i].power};
}
void Renderer::setGlass(int w, int h, int n, const std::vector<std::vector<uint8_t>>& px) {
  MTLTextureDescriptor* t = [MTLTextureDescriptor new];
  t.textureType = MTLTextureType2DArray;
  t.width = w;
  t.height = h;
  t.arrayLength = std::max(1, n);
  t.pixelFormat = MTLPixelFormatRGBA8Unorm;
  t.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
  t.storageMode = MTLStorageModeShared;
  int mips = 1;
  while ((std::max(w, h) >> mips) > 0) mips++;
  t.mipmapLevelCount = mips;
  glassT = [dev newTextureWithDescriptor:t];
  std::vector<simd_float3> avg(std::max(1, n), v3(.3f, .25f, .35f));
  for (int i = 0; i < n; i++) {
    [glassT replaceRegion:MTLRegionMake2D(0, 0, w, h)
              mipmapLevel:0
                    slice:i
                withBytes:px[i].data()
              bytesPerRow:w * 4
            bytesPerImage:w * h * 4];
    double r = 0, g = 0, b = 0;
    for (size_t k = 0; k < px[i].size(); k += 4 * 37) {
      double x = px[i][k] / 255.0, y = px[i][k + 1] / 255.0, z = px[i][k + 2] / 255.0;
      r += x * x;
      g += y * y;
      b += z * z;
    }
    double c = px[i].size() / (4.0 * 37);
    avg[i] = v3(r / c, g / c, b / c);
  }
  id<MTLCommandBuffer> cb = [queue commandBuffer];
  id<MTLComputeCommandEncoder> c = [cb computeCommandEncoder];
  auto level = [&](int k) {
    return [glassT newTextureViewWithPixelFormat:glassT.pixelFormat
                                     textureType:MTLTextureType2DArray
                                          levels:NSMakeRange(k, 1)
                                          slices:NSMakeRange(0, glassT.arrayLength)];
  };
  for (int k = 1; k < mips; k++) {
    [c setTexture:level(k - 1) atIndex:0];
    [c setTexture:level(k) atIndex:1];
    run(c, pso(@"glassDown"), std::max(1, w >> k), std::max(1, h >> k), (int)glassT.arrayLength);
  }
  [c endEncoding];
  [cb commit];
  [cb waitUntilCompleted];
  for (GpuWindow& g : wins)
    if ((int)g.tex < n) g.avg = {avg[g.tex].x, avg[g.tex].y, avg[g.tex].z};
  memcpy(winB.contents, wins.data(), wins.size() * sizeof(GpuWindow));
}
void Renderer::resize(int a, int b, int c, int d, bool denoise) {
  iw = a;
  ih = b;
  ow = c;
  oh = d;
  useFX = denoise;
  fx = nil;
  color = tex(MTLPixelFormatRGBA16Float, a, b);
  depth = tex(MTLPixelFormatR32Float, a, b);
  motion = tex(MTLPixelFormatRG16Float, a, b);
  depthWas = tex(MTLPixelFormatR32Float, a, b);
  comeT = tex(motion.pixelFormat, a, b);
  albT = tex(MTLPixelFormatRGBA8Unorm, a, b);
  specT = tex(MTLPixelFormatRGBA8Unorm, a, b);
  normT = tex(MTLPixelFormatRGBA16Float, a, b);
  roughT = tex(MTLPixelFormatR8Unorm, a, b);
  hitD = tex(MTLPixelFormatR16Float, a, b);
  clearT = tex(MTLPixelFormatRGBA16Float, a, b);
  nearT = tex(MTLPixelFormatR32Float, a, b);
  chipT = tex(MTLPixelFormatRGBA16Float, a, b);
  acc = tex(MTLPixelFormatRGBA32Float, a, b);
  if (denoise) {
    MTLFXTemporalDenoisedScalerDescriptor* f = [MTLFXTemporalDenoisedScalerDescriptor new];
    f.colorTextureFormat = color.pixelFormat;
    f.depthTextureFormat = depth.pixelFormat;
    f.motionTextureFormat = motion.pixelFormat;
    f.diffuseAlbedoTextureFormat = albT.pixelFormat;
    f.specularAlbedoTextureFormat = specT.pixelFormat;
    f.normalTextureFormat = normT.pixelFormat;
    f.roughnessTextureFormat = roughT.pixelFormat;
    f.outputTextureFormat = MTLPixelFormatRGBA16Float;
    f.specularHitDistanceTextureEnabled = YES;
    f.specularHitDistanceTextureFormat = hitD.pixelFormat;
    f.transparencyOverlayTextureEnabled = YES;
    f.transparencyOverlayTextureFormat = clearT.pixelFormat;
    f.inputWidth = a;
    f.inputHeight = b;
    f.outputWidth = c;
    f.outputHeight = d;
    f.requiresSynchronousInitialization = YES;
    fx = [f newTemporalDenoisedScalerWithDevice:dev];
    if (!fx) NSLog(@"The noise filter does not exist for %d x %d to %d x %d", a, b, c, d);
  }
  upscaled = tex(MTLPixelFormatRGBA16Float, c, d, fx ? fx.outputTextureUsage : 0);
  makeShown();
  raw = tex(MTLPixelFormatBGRA8Unorm, c, d);
  for (int i = 0, w = c / 2, h = d / 2; i < 7; i++, w = std::max(1, w / 2), h = std::max(1, h / 2)) {
    bloomT[i] = tex(MTLPixelFormatRGBA16Float, w, h);
    bloomU[i] = tex(MTLPixelFormatRGBA16Float, w, h);
  }
  litT = tex(MTLPixelFormatRGBA16Float, c, d, MTLTextureUsageRenderTarget);
  havePrev = false;
  accN = 0;
}
void Renderer::setWords(const std::vector<uint8_t>& px, int x, int y, int w, int h) {
  wordsW = ow;
  wordsH = oh;
  post.wordsAt = simd_make_int2(x, y);
  wordsT = tex(MTLPixelFormatRGBA8Unorm, w, h);
  wordsSeen = tex(MTLPixelFormatRGBA8Unorm, w, h);
  id<MTLBuffer> b = [dev newBufferWithBytes:px.data() length:px.size() options:MTLResourceStorageModeShared];
  id<MTLCommandBuffer> cb = [queue commandBuffer];
  id<MTLBlitCommandEncoder> e = [cb blitCommandEncoder];
  [e copyFromBuffer:b
             sourceOffset:0
        sourceBytesPerRow:w * 4
      sourceBytesPerImage:px.size()
               sourceSize:MTLSizeMake(w, h, 1)
                toTexture:wordsT
         destinationSlice:0
         destinationLevel:0
        destinationOrigin:MTLOriginMake(0, 0, 0)];
  [e endEncoding];
  [cb commit];
}
void Renderer::makeShown() {
  MTLTextureDescriptor* t = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                               width:ow
                                                                              height:oh
                                                                           mipmapped:NO];
  t.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
  t.storageMode = MTLStorageModeShared;
  shown = [dev newTextureWithDescriptor:t];
}
void Renderer::hold(int pictures, bool follow) {
  if (!shown || !havePrev) return;
  std::swap(shown, held);
  if (!shown || (int)shown.width != ow || (int)shown.height != oh) makeShown();
  heldDepth = depth;
  heldU.viewProj = U.viewProj;
  heldU.follow = follow;
  heldN = pictures;
  heldK = 0;
}
f3 Renderer::sunDirection(const Weather& w) const {
  float lat = 49.4f * PI / 180, dec = -23.44f * PI / 180 * cosf(2 * PI * (w.day + 10) / 365.0f),
        ha = (w.hour - 12) * PI / 12;
  float e = -cosf(dec) * sinf(ha), u = sinf(lat) * sinf(dec) + cosf(lat) * cosf(dec) * cosf(ha),
        n = cosf(lat) * sinf(dec) - sinf(lat) * cosf(dec) * cosf(ha);
  float a = w.azimuthOffset * PI / 180;
  return norm(v3(e * cosf(a) - n * sinf(a), u, -(n * cosf(a) + e * sinf(a))));
}
void Renderer::sky(id<MTLCommandBuffer> cb, const Weather& w) {
  SkyU s{};
  s.sun = sunDirection(w);
  Weather m = w;
  m.hour = fmodf(w.hour + 12.6f, 24);
  m.day = fmodf(w.day + 182, 365);
  s.moon = sunDirection(m);
  if (s.moon.y < 0.25f) {
    s.moon.y = 0.25f;
    s.moon = norm(s.moon);
  }
  s.cloud = w.cloud;
  s.cloudTime = w.cloudTime;
  s.haze = w.haze;
  s.moonPhase = 1;
  s.storm = w.storm;
  s.flash = w.flash;
  s.steps = skySteps;
  // After a jump the whole sky is new. Else each picture renews one eighth, until all of it shows the present weather
  auto same = [](const Weather& a, const Weather& b, float k) {
    return fabsf(a.hour - b.hour) <= .005f * k && fabsf(a.day - b.day) <= .12f * k &&
           fabsf(a.cloud - b.cloud) <= .001f * k && fabsf(a.cloudTime - b.cloudTime) <= .075f * k &&
           fabsf(a.haze - b.haze) <= .001f * k && fabsf(a.storm - b.storm) <= .001f * k;
  };
  if (!lit.skyReady || wholeSky || w.flash != lit.drawn.flash) lit.parts = 8;
  else {
    const bool still = same(w, lit.drawn, 0);
    if (still && lit.parts == 8) return;
    s.fast = !same(w, lit.drawn, 1);
    lit.due += s.fast ? std::max(fresh, .5f) : fresh;
    if (lit.due < 1) return;
    lit.due = 0;
    lit.parts = still ? lit.parts + 1 : 1;
    s.turn = 1 + lit.turn++ % 8;
    s.viewX = U.camX;
    s.viewY = U.camY;
    s.viewZ = U.camZ;
  }
  lit.drawn = w;
  id<MTLComputeCommandEncoder> c = pass(cb, nil, "sky");
  [c setBytes:&s length:sizeof s atIndex:0];
  [c setTexture:transT atIndex:0];
  [c setTexture:multiT atIndex:1];
  [c setTexture:noiseT atIndex:2];
  [c setTexture:lit.sky atIndex:3];
  run(c, pso(@"skyMap"), SKW, SKH);
  [c setTexture:lit.sky atIndex:0];
  [c setTexture:transT atIndex:1];
  [c setBytes:&s length:sizeof s atIndex:0];
  [c setBuffer:lit.sh offset:0 atIndex:1];
  rows(c, pso(@"skySH"), SKY_ROWS, 9 * 16);
  simd_float3 key = s.sun.y > -0.02f ? s.sun : s.moon;
  [c setBytes:&s length:sizeof s atIndex:0];
  [c setBytes:&key length:16 atIndex:1];
  [c setBuffer:lit.shade offset:0 atIndex:2];
  [c setTexture:noiseT atIndex:0];
  run(c, pso(@"cloudShade"), 1, 1);
  [c endEncoding];
}
// the noise filter averages compressed values: a noisy picture gets too dark in it, unless its numbers are small
const float CALM = 1 / 16.f;
static simd_float4x4 viewMat(const View& v, f3& x, f3& y, f3& z) {
  z = norm(v.at - v.eye);
  f3 up = v3(0, 1, 0);
  if (fabsf(z.y) > 0.999f) up = v3(1, 0, 0);
  x = norm(simd_cross(z, up));
  y = simd_cross(x, z);
  if (v.roll) {
    f3 a = x * cosf(v.roll) + y * sinf(v.roll), b = y * cosf(v.roll) - x * sinf(v.roll);
    x = a;
    y = b;
  }
  return simd_matrix_from_rows(simd_make_float4(x, -simd_dot(x, v.eye)), simd_make_float4(y, -simd_dot(y, v.eye)),
                               simd_make_float4(-z, simd_dot(z, v.eye)), simd_make_float4(0, 0, 0, 1));
}
id<MTLComputeCommandEncoder> Renderer::pass(id<MTLCommandBuffer> cb, id<MTLComputeCommandEncoder> before,
                                            const char* name) {
  // every pass has its own encoder. Metal joins encoders that follow each other, and then each step waits for all work
  // before it; a fence keeps them apart, so passes that do not need each other run together
  if (before) [before endEncoding];
  if (!apart) apart = [dev newFence];
  if (!profile) {
    id<MTLComputeCommandEncoder> e = [cb computeCommandEncoder];
    [e updateFence:apart];
    return e;
  }
  MTLComputePassDescriptor* d = [MTLComputePassDescriptor computePassDescriptor];
  const int k = mark(name);
  d.sampleBufferAttachments[0].sampleBuffer = stamps;
  d.sampleBufferAttachments[0].startOfEncoderSampleIndex = k;
  d.sampleBufferAttachments[0].endOfEncoderSampleIndex = k + 1;
  return [cb computeCommandEncoderWithDescriptor:d];
}
id<MTLAccelerationStructureCommandEncoder> Renderer::structures(id<MTLCommandBuffer> cb, const char* name) {
  if (!profile) return [cb accelerationStructureCommandEncoder];
  MTLAccelerationStructurePassDescriptor* d =
      [MTLAccelerationStructurePassDescriptor accelerationStructurePassDescriptor];
  const int k = mark(name);
  d.sampleBufferAttachments[0].sampleBuffer = stamps;
  d.sampleBufferAttachments[0].startOfEncoderSampleIndex = k;
  d.sampleBufferAttachments[0].endOfEncoderSampleIndex = k + 1;
  return [cb accelerationStructureCommandEncoderWithDescriptor:d];
}
int Renderer::mark(const char* name) {  // two time stamps for one step of a profiled frame
  if (!stamps) {
    for (id<MTLCounterSet> c in dev.counterSets)
      if ([c.name isEqualToString:MTLCommonCounterSetTimestamp]) {
        MTLCounterSampleBufferDescriptor* d = [MTLCounterSampleBufferDescriptor new];
        d.counterSet = c;
        d.sampleCount = 64;
        d.storageMode = MTLStorageModeShared;
        stamps = [dev newCounterSampleBufferWithDescriptor:d error:nil];
      }
  }
  stampName.push_back(name);
  return (nStamp += 2) - 2;
}
void Renderer::bindScene(id<MTLComputeCommandEncoder> c) {
  [c setBytes:&U length:sizeof U atIndex:0];
  [c setAccelerationStructure:tlas atBufferIndex:1];
  for (id<MTLAccelerationStructure> a in blas) [c useResource:a usage:MTLResourceUsageRead];
  id<MTLBuffer> B[] = {winB, candleB, instB, lit.cdf, lit.vis, lit.cache, dynB};
  for (int i = 0; i < 7; i++) [c setBuffer:B[i] offset:0 atIndex:2 + i];
  [c setTexture:lit.sky atIndex:0];
  [c setTexture:noiseT atIndex:1];
  [c setTexture:glassT atIndex:2];
}
void Renderer::look(const View& v) {  // for a picture of U.w by U.h points
  f3 x, y, z;
  U.view = viewMat(v, x, y, z);
  const float th = tanf(v.fov * PI / 360), as = ow / (float)oh, near = NEAR;
  U.proj = simd_matrix_from_rows(simd_make_float4(1 / (th * as), 0, 0, 0), simd_make_float4(0, 1 / th, 0, 0),
                                 simd_make_float4(0, 0, 0, near), simd_make_float4(0, 0, -1, 0));
  U.viewProj = U.prevViewProj = simd_mul(U.proj, U.view);
  U.cam = v.eye;
  U.camX = x * th * as;
  U.camY = y * th;
  U.camZ = z;
  U.pixelAngle = 2 * th / U.h;
  U.lensRadius = v.lens;
  U.focus = v.focus;
}
void Renderer::shine(const Weather& w, float time, bool cut) {  // the light outside, the candles and the air
  // a cloud's shadow has a soft edge, also in fast motion
  simd_float3* sh = (simd_float3*)lit.sh.contents;
  const float sees = *(float*)lit.shade.contents, pause = std::clamp(time - lit.shadeAt, 0.f, .1f);
  lit.shadeAt = time;
  lit.shadeNow = cut || sinceCut < 4 ? sees : lit.shadeNow + (sees - lit.shadeNow) * (1 - expf(-pause / .35f));
  const f3 sd = sunDirection(w);
  const bool day = sd.y > -0.02f;
  Weather m = w;
  m.hour = fmodf(w.hour + 12.6f, 24);
  m.day = fmodf(w.day + 182, 365);
  f3 md = sunDirection(m);
  if (md.y < 0.25f) {
    md.y = 0.25f;
    md = norm(md);
  }
  U.sunDir = day ? sd : md;
  U.sunE = (day ? sh[9] * smooth(-0.02f, 0.015f, sd.y) : sh[10]) * lit.shadeNow;
  U.sunCos = cosf(0.00467f * (day ? 1 : 1.2f));
  for (int i = 0; i < 9; i++) U.skySH[i] = sh[i];
  for (int i = 0; i < 16; i++) U.horizon[i] = sh[12 + i];
  U.dust = .0062f * w.dust * (stand.finished ? 1 : .25f + .75f * smooth(.55f, .95f, stand.time));
  U.mist = .0012f * w.haze + .010f * w.storm;
  U.fog = (1.0f + 9 * w.haze + 14 * w.storm) / 16000;
  U.candleGain = w.candles;
  U.wet = w.wet;
  U.night = day ? 0 : 1;
  U.season = w.season;
  U.snow = w.snow;
  U.site = stand.finished ? 0 : smooth(0, .02f, stand.time) * (1 - smooth(.86f, .93f, stand.time));
  U.glassScatter = 0.19f;
  U.glassOn = 1;
  U.nWin = nWin;
  U.nCandle = nCandle;
  U.time = time;
  U.seed = 1;
}
void Renderer::expect(int scene, const View& v, const Weather& w, float bias) {
  if (!soon.light.sky) return;
  if (scene != soon.scene) {
    soon.scene = scene;
    soon.step = 0;
  }
  soon.view = v;
  soon.weather = w;
  soon.bias = bias;
  soon.asked = true;
}
bool Renderer::arrive(int scene) {
  if (scene != soon.scene || soon.step <= 64) {
    resetLight();
    return false;
  }
  std::swap(lit, soon.light);
  lit.out = 0;
  std::swap(fogT, soon.air);
  soon.scene = -1;
  heldN = 0;
  return ready = true;
}
void Renderer::warm(id<MTLCommandBuffer> cb, float time) {
  // one step for the light of the next scene: first the sky, then what each window and candle gives, then the light
  // that the stone sends on, and the air
  soon.asked = false;
  const FrameU now = U;
  std::swap(lit, soon.light);
  if (soon.step == 0) {
    id<MTLBlitCommandEncoder> b = [cb blitCommandEncoder];
    [b fillBuffer:lit.cache range:NSMakeRange(0, lit.cache.length) value:0];
    [b fillBuffer:lit.vis range:NSMakeRange(0, lit.vis.length) value:0];
    [b endEncoding];
    lit.parts = 0;
    lit.drawn = soon.weather;
    lit.skyReady = lit.gridReady = true;
    lit.clear = false;
    soon.sky = nil;
    soon.eye = 1;
  }
  if (lit.parts < 8) {
    sky(cb, soon.weather);
    soon.step = 1;
    if (lit.parts == 8) soon.sky = cb;
  } else if (soon.sky.status == MTLCommandBufferStatusCompleted) {
    const uint k = soon.step++ - 1;
    U.w = SOON_W;
    U.h = SOON_H;
    look(soon.view);
    shine(soon.weather, time, true);
    U.frame = frameNo * 2 + 9000 + k / 8 % 2;
    U.spp = U.lights = U.bounces = 1;
    U.flags = F_ACCUM;
    U.cacheN = 64;
    U.cacheRate = 1;
    if (k > 24) soon.eye = eyeFor(((simd_float4*)soon.meter.contents)->x) * exp2f(soon.bias);
    U.eye = soon.eye;
    U.clampTo = 60 / soon.eye;
    U.exposure = U.lightStep = 1;
    U.xray = U.dustOn = 0;
    U.jitter = simd_make_float2(0, 0);
    id<MTLComputeCommandEncoder> c = pass(cb, nil, "next scene");
    bindScene(c);
    GridU g = {16, k % 16, 1, 1 - 1.f / std::min(k / 16 + 1, 12u), 1};
    [c setBytes:&g length:sizeof g atIndex:9];
    [c setComputePipelineState:pso(@"lightGrid")];
    [c dispatchThreads:MTLSizeMake(GRID_X * GRID_Y * GRID_Z / g.stride + 1, 1, 1)
        threadsPerThreadgroup:MTLSizeMake(32, 1, 1)];
    if (k >= 16) {
      for (int i = 0; i < 10; i++) [c setTexture:i == 0 ? soon.color : i == 1 ? soon.depth : soon.rest atIndex:3 + i];
      run(c, pso(@"pathTrace"), SOON_W, SOON_H);
      // its early pictures count less, because their light is not complete
      const uint n = std::min((k - 16) / 2, 30u);
      [c setTexture:soon.color atIndex:0];
      [c setTexture:soon.mean atIndex:1];
      [c setBytes:&n length:4 atIndex:0];
      run(c, pso(@"accumulate"), SOON_W, SOON_H);
      [c setTexture:soon.mean atIndex:0];
      [c setBuffer:soon.meter offset:0 atIndex:0];
      [c setBytes:&soon.eye length:4 atIndex:1];
      rows(c, pso(@"meterLight"), METER_ROWS, 2 * 16);
      if (k % 8 == 0) {
        [c setTexture:soon.depth atIndex:0];
        [c setTexture:soon.tile atIndex:1];
        run(c, pso(@"fogTile"), FOG_W, FOG_H);
        U.fogKeep = k < 24 ? 0 : .85f;
        bindScene(c);
        [c setTexture:soon.tile atIndex:5];
        [c setTexture:noiseT atIndex:6];
        std::swap(soon.air[0], soon.air[1]);
        [c setTexture:soon.air[1] atIndex:3];
        [c setTexture:soon.air[0] atIndex:4];
        [c setComputePipelineState:pso(@"fogLight")];
        [c dispatchThreads:MTLSizeMake(FOG_W, FOG_H, FOG_D) threadsPerThreadgroup:MTLSizeMake(4, 4, 4)];
      }
    }
    [c endEncoding];
  }
  std::swap(lit, soon.light);
  U = now;
}
void Renderer::encode(id<MTLCommandBuffer> cb, const View& v, const Weather& w, const Quality& q, float time,
                      bool cut) {
  nStamp = 0;
  stampName.clear();
  U.w = iw;
  U.h = ih;
  look(v);
  if (cut && !ready) lit.skyReady = false;
  if (!lit.skyReady || wholeSky) {
    // the light of a new moment must be known before it is used: the values of the sky come back from the GPU
    id<MTLCommandBuffer> c0 = [queue commandBuffer];
    sky(c0, w);
    [c0 commit];
    [c0 waitUntilCompleted];
    lit.skyReady = true;
  } else sky(cb, w);
  raise(cb, cut);
  if (soon.asked) warm(cb, time);
  if (cut) accN = 0;
  // after a cut the eye settles at once
  sinceCut = cut ? 0 : sinceCut + 1;
  if (sinceCut > 2) ready = false;
  const float follow = sinceCut < 14 ? .6f : adapt;
  if (havePrev && !cut) U.prevViewProj = prevVP;
  prevVP = U.viewProj;
  havePrev = true;
  shine(w, time, cut);
  auto halton = [](uint32_t i, int b) {
    float f = 1, r = 0;
    while (i) {
      f /= b;
      r += f * (i % b);
      i /= b;
    }
    return r;
  };
  U.jitter = simd_make_float2(halton(frameNo % 32 + 1, 2) - .5f, halton(frameNo % 32 + 1, 3) - .5f);
  U.frame = frameNo;
  U.spp = q.spp;
  U.flags = q.accum ? F_ACCUM : partFree && moving && v.lens <= 0 && xray <= 0 ? F_CHIPS : 0;
  U.lights = std::max(1, q.lights);
  U.bounces = std::max(1, q.bounces);
  U.cacheN = stand.finished ? q.cacheN : std::min(q.cacheN, 20.f);
  U.cacheRate = stand.finished ? q.cacheRate : std::max(q.cacheRate, .2f);
  U.clampTo = q.accum ? 60 : 32 * CALM;
  U.fogKeep = cut && !ready ? 0 : .92f;
  U.xray = xray;
  U.dustOn = dusty && dust && xray < 1;
  float want = exposure;
  // measured two pictures ago, in units before exposure. After a cut, that was still the other scene
  const simd_float4* seen = (simd_float4*)(ready ? soon.meter : meterB[(frameNo + 1) % 3]).contents;
  if (autoExposure && seen[0].x > 0) want = eyeFor(seen[0].x) * exp2f(exposureBias);
  if (xray > 0 && sinceCut > 0) want = exposure;  // the eye holds still while the forces are shown
  if (autoExposure) {
    if (frameNo < 3 || cut) exposure = want > 0 ? want : exposure;
    else exposure = exp2f(mix(log2f(std::max(exposure, 1e-6f)), log2f(std::max(want, 1e-6f)), follow));
  }
  U.exposure = 1;
  const float pre = q.accum ? 1 : exposure * CALM, show = exposure / pre;
  U.exposure = pre;
  U.eye = exposure;
  if (lit.clear) {
    id<MTLBlitCommandEncoder> bl = [cb blitCommandEncoder];
    [bl fillBuffer:lit.cache range:NSMakeRange(0, lit.cache.length) value:0];
    if (!lit.gridReady) [bl fillBuffer:lit.vis range:NSMakeRange(0, lit.vis.length) value:0];
    [bl endEncoding];
    lit.clear = false;
    lit.out = 0;
  }
  id<MTLComputeCommandEncoder> c = nil;
  {  // the light outside and the light inside, each compared with the picture before
    auto lum = [](simd_float3 e) { return .2126f * e.x + .7152f * e.y + .0722f * e.z; };
    const float out = lum(U.sunE) * std::max(U.sunDir.y, .1f) + 3.14f * std::max(0.f, lum(U.skySH[0])) + 1e-6f,
                in = out + 26 * w.candles;
    if (lit.out <= 0) {
      lit.out = out;
      lit.in = in;
    }
    const float a = logf(in / lit.in), b = logf(out / lit.out);
    auto most = [](float x) {
      x = fabsf(x);
      return x > .8f ? 0 : .7f / std::max(x, 1e-3f);
    };
    const bool moved = fabsf(a) > .01f || fabsf(b) > .01f;
    U.lightStep = !moved ? 1 : v.eye.x > -60 && v.eye.x < 49 && v.eye.y < 36 && fabsf(v.eye.z) < 15 ? expf(a) : expf(b);
    if (moved) {
      simd_float4 k = {expf(a / 2), most(a), expf(b / 2), most(b)};
      c = pass(cb, nil, "light grid");
      [c setBuffer:lit.cache offset:0 atIndex:0];
      [c setBytes:&k length:16 atIndex:1];
      run(c, pso(@"fadeLight"), lit.cache.length / 8, 1);
      lit.out = out;
      lit.in = in;
    }
  }
  if (!c) c = pass(cb, nil, "light grid");
  bindScene(c);
  {
    // A cell asks its lights one after the other, and the pass lasts as long as its slowest cell. So many cells ask
    // only some of their lights in each picture. Both cycles together reach every light of every cell, because their
    // lengths have no common factor. Rays are slow between flying stones: there the cells ask even fewer
    const bool busy = !stand.finished;
    const uint turns = busy ? 2 / std::max(fresh, .5f) : 4 / fresh;
    GridU g = {turns, frameNo % turns, 1, busy ? .6f : .82f, 5};
    if (stand.open.front < 900) g = {8, frameNo * 3 % 8, 1, .6f, 9};
    if (!lit.gridReady) g = {1, 0, 6, 0, 1};
    lit.gridReady = true;
    [c setBytes:&g length:sizeof g atIndex:9];
    id<MTLComputePipelineState> p = pso(@"lightGrid");
    [c setComputePipelineState:p];
    [c dispatchThreads:MTLSizeMake(GRID_X * GRID_Y * GRID_Z / g.stride + 1, 1, 1)
        threadsPerThreadgroup:MTLSizeMake(32, 1, 1)];
  }
  c = pass(cb, c, "paths");
  bindScene(c);
  std::swap(depth, depthWas);
  id<MTLTexture> T[] = {color, depth, motion, albT, specT, normT, roughT, hitD, clearT, nearT};
  for (int i = 0; i < 10; i++) [c setTexture:T[i] atIndex:3 + i];
  run(c, pso(@"pathTrace"), iw, ih);
  if (U.flags & F_CHIPS) {
    [c setTexture:nearT atIndex:3];
    [c setTexture:chipT atIndex:4];
    [c setBuffer:chipB offset:0 atIndex:9];
    run(c, pso(@"chipLight"), iw, ih);
  }
  c = pass(cb, c, "air");
  [c setTexture:depth atIndex:0];
  [c setTexture:tileT atIndex:1];
  run(c, pso(@"fogTile"), FOG_W, FOG_H);
  bindScene(c);
  [c setTexture:tileT atIndex:5];
  [c setTexture:U.dustOn > 0 ? dust->state() : noiseT atIndex:6];
  if (U.dustOn > 0) {
    U.fogKeep = cut && !ready ? 0 : .72f;
    [c setBytes:&U length:sizeof U atIndex:0];
  }
  for (int i = 0, n = cut && !ready ? 6 : q.fogPasses; i < n; i++) {
    if (i) {
      U.fogKeep = .80f;
      U.frame += 101;
      U.prevViewProj = U.viewProj;
      [c setBytes:&U length:sizeof U atIndex:0];
    }
    std::swap(fogT[0], fogT[1]);
    [c setTexture:fogT[1] atIndex:3];
    [c setTexture:fogT[0] atIndex:4];
    [c setComputePipelineState:pso(@"fogLight")];
    [c dispatchThreads:MTLSizeMake(FOG_W, FOG_H, FOG_D) threadsPerThreadgroup:MTLSizeMake(4, 4, 4)];
  }
  [c setTexture:fogT[0] atIndex:0];
  [c setTexture:fogSumT atIndex:1];
  run(c, pso(@"fogSum"), FOG_W, FOG_H);
  id<MTLTexture> hdr = color;
  if (q.accum) {
    [c setTexture:color atIndex:0];
    [c setTexture:acc atIndex:1];
    [c setBytes:&accN length:4 atIndex:0];
    run(c, pso(@"accumulate"), iw, ih);
    accN++;
    hdr = acc;
  }
  if (fx && !q.accum) {
    id<MTLTexture> F[] = {depth, motion, depthWas, comeT};
    for (int i = 0; i < 4; i++) [c setTexture:F[i] atIndex:i];
    run(c, pso(@"setFree"), iw, ih);
  }
  [c endEncoding];
  if (fx && !q.accum) {
    fx.colorTexture = color;
    fx.depthTexture = depth;
    fx.motionTexture = comeT;
    fx.diffuseAlbedoTexture = albT;
    fx.specularAlbedoTexture = specT;
    fx.normalTexture = normT;
    fx.roughnessTexture = roughT;
    fx.specularHitDistanceTexture = hitD;
    fx.transparencyOverlayTexture = clearT;
    fx.outputTexture = upscaled;
    fx.jitterOffsetX = -U.jitter.x;
    fx.jitterOffsetY = -U.jitter.y;
    fx.motionVectorScaleX = 1;
    fx.motionVectorScaleY = 1;
    fx.shouldResetHistory = cut || frameNo == 0;
    fx.depthReversed = YES;
    fx.worldToViewMatrix = U.view;
    fx.viewToClipMatrix = U.proj;
    fx.preExposure = 1;
    [fx encodeToCommandBuffer:cb];
    hdr = upscaled;
  }
  c = pass(cb, nil, "finish");
  bindScene(c);
  [c setTexture:hdr atIndex:3];
  [c setTexture:depth atIndex:4];
  [c setTexture:fogSumT atIndex:5];
  [c setTexture:litT atIndex:6];
  [c setTexture:nearT atIndex:7];
  [c setTexture:chipT atIndex:8];
  run(c, pso(@"fogApply"), ow, oh);
  hdr = litT;
  if (xray > 0 && (netAll || live)) {
    [c endEncoding];
    drawLines(cb, 1 / show);
    c = pass(cb, nil, "finish 2");
  }
  [c setTexture:hdr atIndex:0];
  [c setBuffer:meterB[frameNo % 3] offset:0 atIndex:0];
  [c setBytes:&show length:4 atIndex:1];
  rows(c, pso(@"meterLight"), METER_ROWS, 2 * 16);
  if (!ripples.empty() && stand.finished && !partFree) {
    [c endEncoding];
    drawRipples(cb, 1 / show);
    c = pass(cb, nil, "ripples");
  }
  for (int i = 0; i < 7; i++) {
    const float first = i ? 0 : show;
    [c setTexture:i ? bloomT[i - 1] : hdr atIndex:0];
    [c setTexture:bloomT[i] atIndex:1];
    [c setBytes:&first length:4 atIndex:0];
    run(c, pso(@"bloomDown"), (int)bloomT[i].width, (int)bloomT[i].height);
  }
  for (int i = 5; i >= 0; i--) {
    [c setTexture:i == 5 ? bloomT[6] : bloomU[i + 1] atIndex:0];
    [c setTexture:bloomT[i] atIndex:1];
    [c setTexture:bloomU[i] atIndex:2];
    run(c, pso(@"bloomUp"), (int)bloomT[i].width, (int)bloomT[i].height);
  }
  {
    simd_float4 t = seen[1];
    if (t.x + t.y + t.z > 0) {
      float g = (t.x + t.y + t.z) / 3;
      f3 want = v3(g / std::max(t.x, .05f * g), g / std::max(t.y, .05f * g), g / std::max(t.z, .05f * g));
      want = mix(v3(1, 1, 1), simd_clamp(want, v3(.6f, .6f, .6f), v3(1.7f, 1.7f, 1.7f)), neutral);
      if (!holdBalance) balance = frameNo < 4 || cut ? want : mix(balance, want, follow);
    }
    post.balance = mix(balance, v3(1, 1, 1), xray);
  }
  post.words = wantsWords() ? 0 : words;
  if (post.words > 0) {
    WordsU q = {simd_make_float2(post.wordsAt.x, post.wordsAt.y), simd_make_float2(ow, oh)};
    bindScene(c);
    [c setTexture:wordsT atIndex:3];
    [c setTexture:wordsSeen atIndex:4];
    [c setTexture:depth atIndex:5];
    [c setBytes:&q length:sizeof q atIndex:9];
    run(c, pso(@"wordsBehind"), (int)wordsT.width, (int)wordsT.height);
  }
  const float bloom = post.bloom;
  post.bloom = mix(bloom, .11f, xray);
  post.w = ow;
  post.h = oh;
  post.frame = frameNo;
  post.exposure = show;
  const bool carries = heldK < heldN && !q.accum;
  [c setTexture:hdr atIndex:0];
  [c setTexture:bloomU[0] atIndex:1];
  [c setTexture:carries ? raw : shown atIndex:2];
  [c setTexture:wordsSeen ?: hdr atIndex:3];
  [c setBytes:&post length:sizeof post atIndex:0];
  run(c, pso(@"finish"), ow, oh);
  post.bloom = bloom;
  if (carries) {
    heldU.keep = 1 - smooth(heldN * .2f, heldN, (float)heldK++);
    id<MTLTexture> H[] = {raw, held, depth, heldDepth, shown};
    for (int i = 0; i < 5; i++) [c setTexture:H[i] atIndex:i];
    [c setBytes:&U length:sizeof U atIndex:0];
    [c setBytes:&heldU length:sizeof heldU atIndex:1];
    run(c, pso(@"carry"), ow, oh);
  }
  [c endEncoding];
  if (profile && stamps) {
    int n = nStamp;
    auto names = stampName;
    id<MTLCounterSampleBuffer> sb = stamps;
    auto* out = &passes;
    auto* paths = &pathTime;
    auto* renew = &renewTime;
    [cb addCompletedHandler:^(id<MTLCommandBuffer> b) {
      NSData* d = [sb resolveCounterRange:NSMakeRange(0, n)];
      if (!d) return;
      auto* t = (const MTLCounterResultTimestamp*)d.bytes;
      out->clear();
      for (int i = 0; i + 1 < n; i += 2) out->push_back({names[i / 2], (t[i + 1].timestamp - t[i].timestamp) / 1e6});
      const double all = (b.GPUEndTime - b.GPUStartTime) * 1e3;
      float now = 0;
      for (auto& p : *out)
        if (p.first == "paths") *paths = (float)p.second;
        else if (p.first == "sky" || p.first == "light grid") now += (float)p.second;
      *renew = mix(renew->load(), now, .3f);
      out->push_back({"whole frame", all});
    }];
  }
  float used = pre;
  id<MTLBuffer> mb = meterB[frameNo % 3];
  [cb addCompletedHandler:^(id<MTLCommandBuffer> b) {
    simd_float4* f = (simd_float4*)mb.contents;
    f->x /= used;
    if (b.error) NSLog(@"GPU: %@", b.error);
  }];
  frameNo++;
}
void Renderer::setNetwork(const std::vector<Strut>& s, float x0, float x1) {
  auto inside = [&](const Strut& q) { return q.p[0] > x0 && q.p[0] < x1 && q.q[0] > x0 && q.q[0] < x1; };
  std::vector<Strut> v;
  v.reserve(s.size());
  for (auto& q : s)
    if (!inside(q)) v.push_back(q);
  netRest = (uint)v.size();
  for (auto& q : s)
    if (inside(q)) v.push_back(q);
  netAll = (uint)v.size();
  static_assert(sizeof(Strut) == sizeof(GpuStrut));
  netB = [dev newBufferWithBytes:v.data()
                          length:std::max<size_t>(1, v.size()) * sizeof(Strut)
                         options:MTLResourceStorageModeShared];
}
void Renderer::setLive(const std::vector<Strut>& s) {
  id<MTLBuffer> b = liveB[frameNo % 3];
  size_t need = s.size() * sizeof(Strut);
  if (b.length < need || !b)
    liveB[frameNo % 3] = b = [dev newBufferWithLength:std::max<size_t>(64, need * 5 / 4)
                                              options:MTLResourceStorageModeShared];
  memcpy(b.contents, s.data(), need);
  nLive = (uint)s.size();
  live = true;
}
void Renderer::drawLines(id<MTLCommandBuffer> cb, float scale) {
  if (!linePso) {
    MTLRenderPipelineDescriptor* d = [MTLRenderPipelineDescriptor new];
    d.vertexFunction = [lib newFunctionWithName:@"lineVertex"];
    d.fragmentFunction = [lib newFunctionWithName:@"lineFragment"];
    auto* a = d.colorAttachments[0];
    a.pixelFormat = litT.pixelFormat;
    a.blendingEnabled = YES;
    a.sourceRGBBlendFactor = a.destinationRGBBlendFactor = a.sourceAlphaBlendFactor = a.destinationAlphaBlendFactor =
        MTLBlendFactorOne;
    NSError* e = nil;
    linePso = [dev newRenderPipelineStateWithDescriptor:d error:&e];
    if (!linePso) {
      NSLog(@"The pipeline for the lines: %@", e);
      exit(1);
    }
  }
  MTLRenderPassDescriptor* r = [MTLRenderPassDescriptor renderPassDescriptor];
  r.colorAttachments[0].texture = litT;
  r.colorAttachments[0].loadAction = MTLLoadActionLoad;
  r.colorAttachments[0].storeAction = MTLStoreActionStore;
  id<MTLRenderCommandEncoder> e = [cb renderCommandEncoderWithDescriptor:r];
  [e setRenderPipelineState:linePso];
  f3 c = U.cam, lo = v3(-73, 0, -24), hi = v3(50, 60, 24);
  float far = simd_length(simd_max(simd_max(lo - c, c - hi), v3(0, 0, 0)));
  LineU q{};
  q.viewProj = U.viewProj;
  q.cam = c;
  q.pixel = 2 * simd_length(U.camY) / oh;
  q.time = U.time;
  q.gain = lineGain * xray * scale * mix(1.0f, .42f, smooth(5, 70, far));
  q.radius = .030f;
  q.front = lineFront;
  q.haze = .0022f;
  q.rest = sliceRest;
  q.sliceX = sliceX;
  q.sliceW = sliceW;
  q.parts = far > 60 ? 3 : far > 12 ? 5 : 8;
  [e setVertexBytes:&q length:sizeof q atIndex:1];
  uint n = partFree ? netRest : netAll;
  if (n) {
    [e setVertexBuffer:netB offset:0 atIndex:0];
    [e drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:(q.parts + 1) * 2 instanceCount:n];
  }
  if (partFree && nLive) {
    [e setVertexBuffer:liveB[frameNo % 3] offset:0 atIndex:0];
    [e drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:(q.parts + 1) * 2 instanceCount:nLive];
  }
  [e endEncoding];
}
void Renderer::drawRipples(id<MTLCommandBuffer> cb, float scale) {
  const uint PATHS = 98304, STEPS = 18, PER = 9000;
  if (!ripplePso) {
    MTLRenderPipelineDescriptor* d = [MTLRenderPipelineDescriptor new];
    d.vertexFunction = [lib newFunctionWithName:@"rippleVertex"];
    d.fragmentFunction = [lib newFunctionWithName:@"rippleFragment"];
    auto* a = d.colorAttachments[0];
    a.pixelFormat = litT.pixelFormat;
    a.blendingEnabled = YES;
    a.sourceRGBBlendFactor = a.destinationRGBBlendFactor = a.sourceAlphaBlendFactor = a.destinationAlphaBlendFactor =
        MTLBlendFactorOne;
    NSError* e = nil;
    ripplePso = [dev newRenderPipelineStateWithDescriptor:d error:&e];
    if (!ripplePso) {
      NSLog(@"The pipeline for the ripples: %@", e);
      exit(1);
    }
    hopB = [dev newBufferWithLength:(size_t)PATHS * STEPS * sizeof(GpuHop) options:MTLResourceStorageModePrivate];
  }
  if (simd_distance(hopSrc, rippleSrc) > .01f) {
    hopSrc = rippleSrc;
    struct {
      PF3 src;
      float narrow;
      PF3 face;
      uint seed, steps;
    } u = {{hopSrc.x, hopSrc.y, hopSrc.z}, .85f, {rippleFace.x, rippleFace.y, rippleFace.z}, 5, STEPS};
    id<MTLComputeCommandEncoder> c = [cb computeCommandEncoder];
    [c setBytes:&u length:sizeof u atIndex:0];
    [c setAccelerationStructure:tlas atBufferIndex:1];
    for (id<MTLAccelerationStructure> a in blas) [c useResource:a usage:MTLResourceUsageRead];
    [c setBuffer:hopB offset:0 atIndex:2];
    [c setComputePipelineState:pso(@"ripplePaths")];
    [c dispatchThreads:MTLSizeMake(PATHS, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)];
    [c endEncoding];
  }
  RippleU q{};
  q.viewProj = U.viewProj;
  q.cam = U.cam;
  q.pixel = 2 * simd_length(U.camY) / oh;
  q.radius = .0105f;
  q.trail = .30f;
  q.reach = 60;
  q.gain = rippleGain * scale;
  q.w = ow;
  q.h = oh;
  q.steps = STEPS;
  q.per = PER;
  q.total = PATHS;
  uint n = 0;
  for (size_t i = ripples.size() > 24 ? ripples.size() - 24 : 0; i < ripples.size(); i++)
    q.wave[n++] =
        simd_make_float4(ripples[i].run, ripples[i].power, (float)(ripples[i].first % PATHS), ripples[i].pitch);
  MTLRenderPassDescriptor* r = [MTLRenderPassDescriptor renderPassDescriptor];
  r.colorAttachments[0].texture = litT;
  r.colorAttachments[0].loadAction = MTLLoadActionLoad;
  r.colorAttachments[0].storeAction = MTLStoreActionStore;
  id<MTLRenderCommandEncoder> e = [cb renderCommandEncoderWithDescriptor:r];
  [e setRenderPipelineState:ripplePso];
  [e setVertexBuffer:hopB offset:0 atIndex:0];
  [e setVertexBytes:&q length:sizeof q atIndex:1];
  [e setFragmentBytes:&q length:sizeof q atIndex:1];
  [e setFragmentTexture:depth atIndex:0];
  [e drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4 instanceCount:(NSUInteger)n * PER];
  [e endEncoding];
}
void Renderer::readPixels(std::vector<uint8_t>& p) {
  p.resize(ow * oh * 4);
  [shown getBytes:p.data() bytesPerRow:ow * 4 fromRegion:MTLRegionMake2D(0, 0, ow, oh) mipmapLevel:0];
}
bool Renderer::savePNG(const std::string& path) {
  std::vector<uint8_t> p;
  readPixels(p);
  CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  CGContextRef x = CGBitmapContextCreate(p.data(), ow, oh, 8, ow * 4, cs,
                                         (uint32_t)kCGImageAlphaNoneSkipFirst | (uint32_t)kCGBitmapByteOrder32Little);
  CGImageRef im = CGBitmapContextCreateImage(x);
  bool jpg = path.size() > 4 && path.substr(path.size() - 4) == ".jpg";
  CGImageDestinationRef d =
      CGImageDestinationCreateWithURL((__bridge CFURLRef)[NSURL fileURLWithPath:@(path.c_str())],
                                      (__bridge CFStringRef)(jpg ? UTTypeJPEG : UTTypePNG).identifier, 1, NULL);
  bool ok = false;
  if (d) {
    CGImageDestinationAddImage(
        d, im,
        (__bridge CFDictionaryRef)
            @{(__bridge id)kCGImageDestinationLossyCompressionQuality : @0.92});
    ok = CGImageDestinationFinalize(d);
    CFRelease(d);
  }
  CGImageRelease(im);
  CGContextRelease(x);
  CGColorSpaceRelease(cs);
  return ok;
}

void Renderer::bench() {
  id<MTLBuffer> n = [dev newBufferWithLength:4 options:MTLResourceStorageModeShared];
  resize(1024, 1024, 1024, 1024, false);
  View v;
  Weather w;
  Quality q;
  id<MTLCommandBuffer> c0 = [queue commandBuffer];
  encode(c0, v, w, q, 0, true);
  [c0 commit];
  [c0 waitUntilCompleted];
  for (int k = 0; k < 3; k++) {
    *(uint*)n.contents = 0;
    id<MTLCommandBuffer> cb = [queue commandBuffer];
    id<MTLComputeCommandEncoder> c = [cb computeCommandEncoder];
    bindScene(c);
    [c setBuffer:n offset:0 atIndex:9];
    run(c, pso(@"rayBench"), 1024, 1024);
    [c endEncoding];
    [cb commit];
    [cb waitUntilCompleted];
    double t = cb.GPUEndTime - cb.GPUStartTime;
    fprintf(stderr, "bench: %.2f M rays in %.2f ms, %.0f M rays/s\n", *(uint*)n.contents / 1e6, t * 1e3,
            *(uint*)n.contents / t / 1e6);
  }
}

void Renderer::feel(id<MTLCommandBuffer> cb, const std::vector<Feeler>& q) {
  if (q.empty()) return;
  id<MTLBuffer> b = feelB[frameNo % 3];
  if (!b) feelB[frameNo % 3] = b = [dev newBufferWithLength:sizeof(Feeler) * 64 options:MTLResourceStorageModeShared];
  size_t n = std::min<size_t>(64, q.size());
  memcpy(b.contents, q.data(), n * sizeof(Feeler));
  id<MTLComputeCommandEncoder> c = [cb computeCommandEncoder];
  [c setBuffer:b offset:0 atIndex:0];
  [c setAccelerationStructure:tlas atBufferIndex:1];
  for (id<MTLAccelerationStructure> a in blas) [c useResource:a usage:MTLResourceUsageRead];
  [c setComputePipelineState:pso(@"feel")];
  [c dispatchThreads:MTLSizeMake(n, 1, 1) threadsPerThreadgroup:MTLSizeMake(16, 1, 1)];
  [c endEncoding];
  [cb addCompletedHandler:^(id<MTLCommandBuffer>) {
    std::lock_guard<std::mutex> g(foundM);
    found.assign((const Feeler*)b.contents, (const Feeler*)b.contents + n);
  }];
}

static const int BINS = 14000;
Renderer::Ears Renderer::listen(f3 src, f3 face, float narrow, f3 ear, f3 look, int rays) {
  Ears e;
  e.src = src;
  e.face = face;
  e.ear = ear;
  e.narrow = narrow;
  e.rays = rays;
  e.left = norm(simd_cross(v3(0, 1, 0), look));
  size_t n = ((size_t)BINS * 16 + 1) * 4;
  e.hist = [dev newBufferWithLength:n options:MTLResourceStorageModeShared];
  memset(e.hist.contents, 0, n);
  e.way = [dev newBufferWithLength:(size_t)rays * 60 options:MTLResourceStorageModePrivate];
  return e;
}
void Renderer::listenMore(id<MTLCommandBuffer> cb, std::vector<Ears>& ears, int steps) {
  id<MTLComputeCommandEncoder> c = [cb computeCommandEncoderWithDispatchType:MTLDispatchTypeConcurrent];
  [c setComputePipelineState:pso(@"soundRays")];
  [c setAccelerationStructure:tlas atBufferIndex:1];
  for (id<MTLAccelerationStructure> a in blas) [c useResource:a usage:MTLResourceUsageRead];
  [c setBuffer:winB offset:0 atIndex:2];
  for (Ears& e : ears) {
    struct {
      PF3_ src;
      float narrow;
      PF3_ ear;
      uint at;
      PF3_ left;
      uint steps;
      PF3_ face;
      float pad;
    } q = {{e.src.x, e.src.y, e.src.z},    e.narrow,    {e.ear.x, e.ear.y, e.ear.z},    (uint)e.at,
           {e.left.x, e.left.y, e.left.z}, (uint)steps, {e.face.x, e.face.y, e.face.z}, 0};
    e.at += steps;
    [c setBytes:&q length:sizeof q atIndex:0];
    [c setBuffer:e.hist offset:0 atIndex:3];
    [c setBuffer:e.way offset:0 atIndex:4];
    [c dispatchThreads:MTLSizeMake(e.rays, 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)];
  }
  [c endEncoding];
}
Echo Renderer::heard(const Ears& e) {
  Echo E;
  E.bins = BINS;
  const float* h = (const float*)e.hist.contents;
  E.e.assign(h, h + (size_t)BINS * 16);
  for (float& x : E.e) x /= e.rays;
  f3 d = e.ear - e.src;
  E.dist = simd_length(d);
  d /= E.dist;
  E.side = simd_dot(d, e.left);
  E.direct = h[(size_t)BINS * 16] > 0;
  return E;
}
Echo Renderer::hear(f3 src, f3 face, float narrow, f3 ear, f3 look, int rays) {
  id<MTLCommandBuffer> c0 = [queue commandBuffer];
  raise(c0, true);
  frameNo++;
  [c0 commit];
  [c0 waitUntilCompleted];
  std::vector<Ears> e = {listen(src, face, narrow, ear, look, rays)};
  while (!e[0].done()) {
    id<MTLCommandBuffer> cb = [queue commandBuffer];
    listenMore(cb, e, 34);
    [cb commit];
    [cb waitUntilCompleted];
    if (cb.error) NSLog(@"Sound rays: %@", cb.error);
  }
  return heard(e[0]);
}
