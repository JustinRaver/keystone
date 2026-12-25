#include "cards.h"
#import <AppKit/AppKit.h>

static NSFont* serif(CGFloat size, NSFontWeight w) {
  NSFont* f = [NSFont systemFontOfSize:size weight:w];
  return [NSFont fontWithDescriptor:[f.fontDescriptor fontDescriptorWithDesign:NSFontDescriptorSystemDesignSerif]
                                        ?: f.fontDescriptor
                               size:size];
}
static void line(NSString* s, NSFont* f, double y, double w, float a, double track, double left = -1) {
  // in the middle of the picture, or from the left end
  NSShadow* sh = [NSShadow new];
  sh.shadowColor = [NSColor colorWithWhite:0 alpha:.55 * a];
  sh.shadowBlurRadius = f.pointSize * .35;
  sh.shadowOffset = NSZeroSize;
  NSDictionary* d = @{
    NSFontAttributeName : f,
    NSForegroundColorAttributeName : [NSColor colorWithSRGBRed:1 green:.975 blue:.93 alpha:a],
    NSKernAttributeName : @(track * f.pointSize),
    NSShadowAttributeName : sh
  };
  NSSize z = [s sizeWithAttributes:d];
  [s drawAtPoint:NSMakePoint(left >= 0 ? left : (w - z.width + track * f.pointSize) / 2, y) withAttributes:d];
}
CGPoint drawTitle(CGContextRef c, double w, double h) {
  static NSString* const fact[] = {@"68 million triangles, lit by path tracing",
                                   @"123 stained glass windows, painted by code",
                                   @"83,982 tonnes, balanced joint by joint",
                                   @"Organ and choir, echoed by its own walls", @"No models, no photos, no samples"};
  NSGraphicsContext* was = NSGraphicsContext.currentContext;
  NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:c flipped:NO];
  const double size = std::min(h * .175, w * .0985), x = w * .052, in = x + size * .055;
  double y = h * .945 - 1.2 * size;
  line(@"Keystone", serif(size, NSFontWeightRegular), y, w, 1, -.005, x);
  y -= size * .29;
  line(@"227,847 stones, laid one by one", serif(size * .24, NSFontWeightMedium), y, w, 1, .005, in);
  y -= size * .06;
  for (NSString* f : fact) {
    y -= size * .245;
    line(f, serif(size * .172, NSFontWeightRegular), y, w, .92, .01, in);
  }
  NSGraphicsContext.currentContext = was;
  return CGPointMake(in, y);
}
void layTitle(Renderer& R) {
  if (!R.wantsWords()) return;
  const int w = R.width(), h = R.height();
  std::vector<uint8_t> px((size_t)w * h * 4);
  CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  CGContextRef c = CGBitmapContextCreate(px.data(), w, h, 8, w * 4, cs, (uint32_t)kCGImageAlphaPremultipliedLast);
  drawTitle(c, w, h);
  CGContextRelease(c);
  CGColorSpaceRelease(cs);
  int x0 = w, x1 = 0, y0 = h, y1 = 0;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++)
      if (px[((size_t)y * w + x) * 4 + 3]) {
        x0 = std::min(x0, x);
        x1 = std::max(x1, x + 1);
        y0 = std::min(y0, y);
        y1 = std::max(y1, y + 1);
      }
  std::vector<uint8_t> cut;
  for (int y = y0; y < y1; y++)
    cut.insert(cut.end(), &px[((size_t)y * w + x0) * 4], &px[((size_t)y * w + x0) * 4] + (x1 - x0) * 4);
  R.setWords(cut, x0, y0, x1 - x0, y1 - y0);
}
void drawCards(CGContextRef c, double w, double h, const Moment& m, double lift) {
  const float end = m.end;
  NSGraphicsContext* was = NSGraphicsContext.currentContext;
  NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:c flipped:NO];
  const double k = h / 1080;
  if (end > 0) {
    line(@"Every stone was cut, placed and lit by code.", serif(34 * k, NSFontWeightRegular), h * .80, w, end, .005);
    line(@"The echo is the echo of these walls.", serif(34 * k, NSFontWeightRegular), h * .80 - 50 * k, w, end, .005);
    line(@"The stones carry their own weight.", serif(34 * k, NSFontWeightRegular), h * .80 - 100 * k, w, end, .005);
  }
  if (m.said > 0) line(@(m.caption), serif(30 * k, NSFontWeightRegular), h * .075 + lift, w, m.said, .005);
  NSGraphicsContext.currentContext = was;
}
