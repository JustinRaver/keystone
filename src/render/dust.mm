#import "dust.h"
static const MTLSize ALL = MTLSizeMake(DUST_X, DUST_Y, DUST_Z), GROUP = MTLSizeMake(8, 4, 4);
Dust::Dust(id<MTLDevice> d, std::function<id<MTLComputePipelineState>(NSString*)> f) : pso(f) {
  auto make = [&](MTLPixelFormat p, bool shared) {
    MTLTextureDescriptor* t = [MTLTextureDescriptor new];
    t.textureType = MTLTextureType3D;
    t.width = DUST_X;
    t.height = DUST_Y;
    t.depth = DUST_Z;
    t.pixelFormat = p;
    t.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
    t.storageMode = shared ? MTLStorageModeShared : MTLStorageModePrivate;
    return [d newTextureWithDescriptor:t];
  };
  for (int i = 0; i < 2; i++) {
    v[i] = make(MTLPixelFormatRGBA16Float, false);
    press[i] = make(MTLPixelFormatR32Float, false);
  }
  div = make(MTLPixelFormatR16Float, false);
  curl = make(MTLPixelFormatRGBA16Float, false);
  solid = make(MTLPixelFormatR8Unorm, true);
  size_t n = (size_t)DUST_X * DUST_Y * DUST_Z;
  for (int i = 0; i < 3; i++) {
    push[i] = [d newBufferWithLength:n * 8 options:MTLResourceStorageModeShared];
    add[i] = [d newBufferWithLength:n * 4 options:MTLResourceStorageModeShared];
    memset(push[i].contents, 0, n * 8);
    memset(add[i].contents, 0, n * 4);
  }
}
void Dust::walls(const std::vector<float>& s) {
  std::vector<uint8_t> b(s.size());
  for (size_t i = 0; i < b.size(); i++) b[i] = (uint8_t)(clampf(s[i], 0, 1) * 255);
  [solid replaceRegion:MTLRegionMake3D(0, 0, 0, DUST_X, DUST_Y, DUST_Z)
           mipmapLevel:0
                 slice:0
             withBytes:b.data()
           bytesPerRow:DUST_X
         bytesPerImage:DUST_X * DUST_Y];
}
void Dust::gather(const std::vector<Puff>& puffs) {
  turn = (turn + 1) % 3;
  auto* P = (__fp16*)push[turn].contents;
  auto* A = (__fp16*)add[turn].contents;
  for (uint32_t k : used[turn]) {
    memset(P + 4ull * k, 0, 8);
    memset(A + 2ull * k, 0, 4);
  }
  used[turn].clear();
  const f3 O = DUST_O;
  for (const Puff& q : puffs) {
    f3 c = (q.p - O) / DUST_CELL - .5f;
    float r = q.r / DUST_CELL + .5f;
    int lo[3], hi[3];
    const int lim[3] = {DUST_X, DUST_Y, DUST_Z};
    for (int i = 0; i < 3; i++) {
      lo[i] = std::max(0, (int)ceilf(c[i] - r));
      hi[i] = std::min(lim[i] - 1, (int)floorf(c[i] + r));
    }
    for (int z = lo[2]; z <= hi[2]; z++)
      for (int y = lo[1]; y <= hi[1]; y++)
        for (int x = lo[0]; x <= hi[0]; x++) {
          f3 d = v3(x, y, z) - c;
          float g = 1 - simd_length(d) / r;
          if (g <= 0) continue;
          uint32_t k = index(x, y, z);
          __fp16 *p = P + 4ull * k, *a = A + 2ull * k;
          if (!p[3] && !a[0] && !a[1]) used[turn].push_back(k);
          float w = q.pull * g, old = p[3], sum = old + w;
          if (sum > 1e-5f)
            for (int i = 0; i < 3; i++) p[i] = (__fp16)((p[i] * old + q.v[i] * w) / sum);
          p[3] = (__fp16)std::min(sum, 1.f);
          a[0] = (__fp16)std::min(a[0] + q.dust * g, 40.f);
          a[1] = (__fp16)std::min(a[1] + q.blow * g, 60.f);
        }
  }
}
void Dust::flow(id<MTLCommandBuffer> cb, float dt, int from, int to, int rounds) {
  // the rounds of the pressure from..to. The first also move the air, the last also take the pressure out of it
  id<MTLComputeCommandEncoder> c = [cb computeCommandEncoder];
  auto go = [&](NSString* n) {
    [c setComputePipelineState:pso(n)];
    [c dispatchThreads:ALL threadsPerThreadgroup:GROUP];
  };
  auto tex = [&](std::initializer_list<id<MTLTexture>> t) {
    int i = 0;
    for (id<MTLTexture> q : t) [c setTexture:q atIndex:i++];
  };
  if (fresh) {
    tex({v[0], v[1], press[0], press[1]});
    go(@"dustClear");
    fresh = false;
  }
  DustU u{dt, 1.3f, .12f, expf(-.035f * dt)};
  [c setBytes:&u length:sizeof u atIndex:0];
  [c setBuffer:push[turn] offset:0 atIndex:1];
  [c setBuffer:add[turn] offset:0 atIndex:2];
  if (from == 0) {
    tex({v[0], curl});
    go(@"dustCurl");
    tex({v[0], v[1], curl, solid});
    go(@"dustMove");
    std::swap(v[0], v[1]);
    tex({v[0], solid, div});
    go(@"dustDiv");
  }
  for (int i = from; i < to; i++) {
    tex({press[0], div, solid, press[1]});
    go(@"dustPress");
    std::swap(press[0], press[1]);
  }
  if (to == rounds) {
    tex({v[0], press[0], solid, v[1]});
    go(@"dustFlow");
    std::swap(v[0], v[1]);
  }
  [c endEncoding];
}
void Dust::step(id<MTLCommandBuffer> cb, const std::vector<Puff>& puffs, float dt) {
  gather(puffs);
  open = 0;
  const int parts = std::max(1, (int)ceilf(dt / .0175f));
  for (int i = 0; i < parts; i++) flow(cb, dt / parts, 0, 26, 26);
}
void Dust::half(id<MTLCommandBuffer> cb, const std::vector<Puff>& puffs, float dt) {
  gather(puffs);
  flow(cb, open = dt, 0, 6, 20);
}
void Dust::rest(id<MTLCommandBuffer> cb) {
  flow(cb, open, 6, 20, 20);
  open = 0;
}

static void copyAll(id<MTLCommandBuffer> cb, id<MTLTexture> a, id<MTLTexture> b) {
  id<MTLBlitCommandEncoder> e = [cb blitCommandEncoder];
  [e copyFromTexture:a toTexture:b];
  [e endEncoding];
}
id<MTLTexture> Dust::keep(id<MTLCommandBuffer> cb) {
  MTLTextureDescriptor* t = [MTLTextureDescriptor new];
  t.textureType = MTLTextureType3D;
  t.width = DUST_X;
  t.height = DUST_Y;
  t.depth = DUST_Z;
  t.pixelFormat = v[0].pixelFormat;
  t.usage = MTLTextureUsageShaderRead;
  t.storageMode = MTLStorageModePrivate;
  id<MTLTexture> k = [v[0].device newTextureWithDescriptor:t];
  copyAll(cb, v[0], k);
  return k;
}
void Dust::back(id<MTLCommandBuffer> cb, id<MTLTexture> k) {
  copyAll(cb, k, v[0]);
  fresh = false;
  open = 0;
}
