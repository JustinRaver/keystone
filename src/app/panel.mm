#include "panel.h"
#include "cards.h"
#import <ImageIO/ImageIO.h>

static NSColor* gold() { return [NSColor colorWithSRGBRed:.96 green:.75 blue:.40 alpha:1]; }
static NSFont* serif(CGFloat size, NSFontWeight w = NSFontWeightRegular) {
  NSFont* f = [NSFont systemFontOfSize:size weight:w];
  return [NSFont fontWithDescriptor:[f.fontDescriptor fontDescriptorWithDesign:NSFontDescriptorSystemDesignSerif]
                                        ?: f.fontDescriptor
                               size:size];
}
static NSTextField* text(NSString* s, NSFont* f, NSColor* c) {
  NSTextField* t = [NSTextField labelWithString:s];
  t.font = f;
  t.textColor = c;
  t.translatesAutoresizingMaskIntoConstraints = NO;
  [t setContentCompressionResistancePriority:NSLayoutPriorityRequired
                              forOrientation:NSLayoutConstraintOrientationHorizontal];
  return t;
}
static NSTextField* small(NSString* s) {
  return text(s, [NSFont systemFontOfSize:12 weight:NSFontWeightMedium], [NSColor colorWithWhite:1 alpha:.72]);
}
static NSTextField* figure(NSString* s) {
  return text(s, [NSFont monospacedDigitSystemFontOfSize:12 weight:NSFontWeightMedium], NSColor.labelColor);
}
static NSStackView* row(NSArray<NSView*>* v, CGFloat gap = 10) {
  NSStackView* s = [NSStackView stackViewWithViews:v];
  s.orientation = NSUserInterfaceLayoutOrientationHorizontal;
  s.alignment = NSLayoutAttributeCenterY;
  s.spacing = gap;
  s.translatesAutoresizingMaskIntoConstraints = NO;
  return s;
}
static NSStackView* column(NSArray<NSView*>* v, CGFloat gap = 10) {
  NSStackView* s = [NSStackView stackViewWithViews:v];
  s.orientation = NSUserInterfaceLayoutOrientationVertical;
  s.alignment = NSLayoutAttributeLeading;
  s.spacing = gap;
  s.translatesAutoresizingMaskIntoConstraints = NO;
  return s;
}
static void broad(NSView* v, CGFloat w) { [v.widthAnchor constraintEqualToConstant:w].active = YES; }
static NSImage* symbol(NSString* n, CGFloat size = 14) {
  return [[NSImage imageWithSystemSymbolName:n accessibilityDescription:nil]
      imageWithSymbolConfiguration:[NSImageSymbolConfiguration configurationWithPointSize:size
                                                                                   weight:NSFontWeightSemibold]];
}
static NSString* clockOf(double s) {
  int n = std::max(0, (int)s);
  return [NSString stringWithFormat:@"%d:%02d", n / 60, n % 60];
}
static NSString* thousands(uint32_t n) {
  static NSNumberFormatter* f;
  if (!f) {
    f = [NSNumberFormatter new];
    f.numberStyle = NSNumberFormatterDecimalStyle;
    f.locale = [NSLocale localeWithLocaleIdentifier:@"en_US"];
  }
  return [f stringFromNumber:@(n)];
}

@interface Act : NSObject {
 @public
  void (^todo)(id);
}
@end
@implementation Act
- (void)go:(id)s {
  todo(s);
}
@end
static NSMutableArray* kept() {
  static NSMutableArray* a;
  if (!a) a = [NSMutableArray new];
  return a;
}
template <class T>
static T* on(T* c, void (^f)(id)) {
  Act* a = [Act new];
  a->todo = f;
  [kept() addObject:a];
  c.target = a;
  c.action = @selector(go:);
  return c;
}
static NSSlider* slider(double lo, double hi, CGFloat w, NSString* name, void (^f)(double)) {
  NSSlider* s = [NSSlider sliderWithValue:lo minValue:lo maxValue:hi target:nil action:nil];
  s.continuous = YES;
  s.controlSize = NSControlSizeSmall;
  s.trackFillColor = gold();
  s.accessibilityLabel = name;
  s.refusesFirstResponder = YES;
  s.translatesAutoresizingMaskIntoConstraints = NO;
  broad(s, w);
  return on(s, ^(id q) { f(((NSSlider*)q).doubleValue); });
}
// a flat button whose text can be read over any picture; gold while it is on
@interface Chip : NSButton {
 @public
  CGFloat size;
}
@end
@implementation Chip {
  BOOL _over;
}
- (void)updateTrackingAreas {
  [super updateTrackingAreas];
  for (NSTrackingArea* a in self.trackingAreas.copy) [self removeTrackingArea:a];
  [self addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect
                                                     options:NSTrackingMouseEnteredAndExited |
                                                             NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect
                                                       owner:self
                                                    userInfo:nil]];
}
- (void)mouseEntered:(NSEvent*)e {
  _over = YES;
  self.needsDisplay = YES;
}
- (void)mouseExited:(NSEvent*)e {
  _over = NO;
  self.needsDisplay = YES;
}
- (NSDictionary*)look {
  return @{
    NSFontAttributeName : [NSFont systemFontOfSize:size > 26 ? 13 : 12 weight:NSFontWeightMedium],
    NSForegroundColorAttributeName : self.state == NSControlStateValueOn
        ? [NSColor colorWithWhite:.10 alpha:1]
        : [NSColor colorWithWhite:1 alpha:self.enabled ? .94 : .45]
  };
}
- (NSSize)intrinsicContentSize {
  if (!self.title.length) return NSMakeSize(size, size);
  CGFloat w = [self.title sizeWithAttributes:self.look].width;
  return NSMakeSize(ceil(w) + size * .9 + (self.image ? 22 : 0), size);
}
- (void)drawRect:(NSRect)r {
  const bool on = self.state == NSControlStateValueOn;
  NSRect b = self.bounds;
  [(on ? gold()
       : [NSColor colorWithWhite:1 alpha:!self.enabled        ? .05
                                         : self.isHighlighted ? .30
                                         : _over              ? .20
                                                              : .11]) setFill];
  [[NSBezierPath bezierPathWithRoundedRect:b xRadius:b.size.height / 2 yRadius:b.size.height / 2] fill];
  NSDictionary* d = self.look;
  NSSize t = self.title.length ? [self.title sizeWithAttributes:d] : NSZeroSize;
  double x = (b.size.width - t.width) / 2;
  if (self.image) {
    NSImage* i = [self.image
        imageWithSymbolConfiguration:[NSImageSymbolConfiguration
                                         configurationWithPaletteColors:@[ d[NSForegroundColorAttributeName] ]]];
    NSSize z = i.size;
    double all = z.width + (t.width ? 7 + t.width : 0), ix = (b.size.width - all) / 2;
    [i drawInRect:NSMakeRect(ix, (b.size.height - z.height) / 2, z.width, z.height)
              fromRect:NSZeroRect
             operation:NSCompositingOperationSourceOver
              fraction:1
        respectFlipped:YES
                 hints:nil];
    x = ix + z.width + 7;
  }
  if (t.width) [self.title drawAtPoint:NSMakePoint(x, (b.size.height - t.height) / 2) withAttributes:d];
}
- (NSEdgeInsets)alignmentRectInsets {
  return NSEdgeInsetsZero;
}
- (void)setTitle:(NSString*)t {
  [super setTitle:t];
  [self invalidateIntrinsicContentSize];
  self.needsDisplay = YES;
}
@end
static NSButton* button(NSString* title, NSString* sym, void (^f)(void), CGFloat size = 30) {
  Chip* b = [Chip buttonWithTitle:title ?: @"" target:nil action:nil];
  b->size = size;
  b.bordered = NO;
  if (sym) b.image = symbol(sym);
  b.refusesFirstResponder = YES;
  b.translatesAutoresizingMaskIntoConstraints = NO;
  [b.heightAnchor constraintEqualToConstant:size].active = YES;
  if (!title.length) [b.widthAnchor constraintEqualToConstant:size].active = YES;
  return on(b, ^(id) { f(); });
}
static NSSwitch* toggle(NSString* name, void (^f)(BOOL)) {
  NSSwitch* s = [NSSwitch new];
  s.controlSize = NSControlSizeSmall;
  s.accessibilityLabel = name;
  s.refusesFirstResponder = YES;
  s.translatesAutoresizingMaskIntoConstraints = NO;
  return on(s, ^(id q) { f(((NSSwitch*)q).state == NSControlStateValueOn); });
}

// ---------------------------------------------------------------- the strip of shots
@interface Reel : NSView {
 @public
  Live* live;
  double at, length;
  int reel;
}
@end
@implementation Reel {
  double _hover;
}
- (instancetype)init {
  self = [super initWithFrame:NSZeroRect];
  self.translatesAutoresizingMaskIntoConstraints = NO;
  _hover = -1;
  [self.heightAnchor constraintEqualToConstant:34].active = YES;
  [self addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect
                                                     options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited |
                                                             NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect
                                                       owner:self
                                                    userInfo:nil]];
  self.accessibilityElement = YES;
  self.accessibilityRole = NSAccessibilitySliderRole;
  self.accessibilityLabel = @"Place in the film";
  return self;
}
- (const Film&)film {
  return reel ? theFall() : theFilm();
}
- (void)drawRect:(NSRect)r {
  const Film& F = self.film;
  double W = self.bounds.size.width, k = W / F.length;
  CGFloat y = 6, h = 6;
  for (int i = 0; i < F.shots(); i++) {
    double a = F.start(i) * k + 1, b = F.start(i + 1) * k - 1;
    bool here = _hover >= F.start(i) && _hover < F.start(i + 1);
    NSRect q = NSMakeRect(a, here ? y - 1.5 : y, b - a, here ? h + 3 : h);
    [[NSColor colorWithWhite:1 alpha:here ? .42 : .24] setFill];
    [[NSBezierPath bezierPathWithRoundedRect:q xRadius:3 yRadius:3] fill];
    double c = std::min(b, at * k);
    if (c > a) {
      q.size.width = c - a;
      [gold() setFill];
      [[NSBezierPath bezierPathWithRoundedRect:q xRadius:std::min(3.0, q.size.width / 2) yRadius:3] fill];
    }
  }
  double x = std::clamp(at * k, 5.0, W - 5);
  [NSColor.whiteColor setFill];
  [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x - 6, y + h / 2 - 6, 12, 12)] fill];
  if (_hover >= 0) {
    int s = 0;
    while (s + 1 < F.shots() && _hover >= F.start(s + 1)) s++;
    NSString* t = [NSString stringWithFormat:@"%s", F.name(s)];
    NSDictionary* d = @{
      NSFontAttributeName : [NSFont systemFontOfSize:11 weight:NSFontWeightMedium],
      NSForegroundColorAttributeName : NSColor.labelColor
    };
    NSSize z = [t sizeWithAttributes:d];
    [t drawAtPoint:NSMakePoint(std::clamp(_hover * k - z.width / 2, 0.0, W - z.width), 18) withAttributes:d];
  }
}
- (double)timeOf:(NSEvent*)e {
  return std::clamp([self convertPoint:e.locationInWindow fromView:nil].x / self.bounds.size.width, 0.0, .9995) *
         self.film.length;
}
- (void)mouseMoved:(NSEvent*)e {
  _hover = [self timeOf:e];
  self.needsDisplay = YES;
}
- (void)mouseExited:(NSEvent*)e {
  _hover = -1;
  self.needsDisplay = YES;
}
- (void)mouseDown:(NSEvent*)e {
  [self mouseDragged:e];
}
- (void)mouseDragged:(NSEvent*)e {
  _hover = at = [self timeOf:e];
  double t = at;
  live->tell([t](World& w) {
    w.film = t;
    w.plays = false;
  });
  self.needsDisplay = YES;
}
- (void)mouseUp:(NSEvent*)e {
  double t = [self timeOf:e];
  live->tell([t](World& w) {
    w.goFilm = t;
    w.plays = true;
  });
}
- (BOOL)acceptsFirstMouse:(NSEvent*)e {
  return YES;
}
@end

// ---------------------------------------------------------------- the keys of the organ
@interface Keys : NSView {
 @public
  Hall* hall;
  int octave;
}
@end
@implementation Keys {
  int _mouse;
}
static const int FIRST = 36, WHITES = 33;  // C2 to G6
static const int STEP[7] = {0, 2, 4, 5, 7, 9, 11};
- (instancetype)init {
  self = [super initWithFrame:NSZeroRect];
  octave = 0;
  _mouse = -1;
  self.translatesAutoresizingMaskIntoConstraints = NO;
  [self.heightAnchor constraintEqualToConstant:78].active = YES;
  self.accessibilityElement = YES;
  self.accessibilityLabel = @"Keys of the organ";
  return self;
}
- (int)white:(int)i {
  return FIRST + i / 7 * 12 + STEP[i % 7];
}
- (void)drawRect:(NSRect)r {
  double W = self.bounds.size.width / WHITES, H = self.bounds.size.height;
  static const char* L[] = {"A", "W", "S", "E", "D", "F", "T", "G", "Y", "H", "U", "J", "K", "O", "L", "P", ";"};
  int base = 60 + octave * 12;
  auto letter = [&](int m, double x, double y, NSColor* c) {
    int k = m - base;
    if (k < 0 || k > 16) return;
    NSString* s = @(L[k]);
    NSDictionary* d = @{
      NSFontAttributeName : [NSFont systemFontOfSize:10 weight:NSFontWeightSemibold],
      NSForegroundColorAttributeName : c
    };
    [s drawAtPoint:NSMakePoint(x - [s sizeWithAttributes:d].width / 2, y) withAttributes:d];
  };
  for (int i = 0; i < WHITES; i++) {
    int m = [self white:i];
    NSBezierPath* p = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(i * W + .75, 0, W - 1.5, H)
                                                      xRadius:3
                                                      yRadius:3];
    [(hall->down(m) ? gold() : [NSColor colorWithWhite:.93 alpha:.94]) setFill];
    [p fill];
    letter(m, (i + .5) * W, 6, [NSColor colorWithWhite:.25 alpha:1]);
  }
  for (int i = 0; i + 1 < WHITES; i++)
    if (int s = i % 7; s != 2 && s != 6) {
      int m = [self white:i] + 1;
      double x = (i + 1) * W;
      NSBezierPath* p = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(x - W * .3, H * .38, W * .6, H * .62)
                                                        xRadius:2.5
                                                        yRadius:2.5];
      [(hall->down(m) ? gold() : [NSColor colorWithWhite:.09 alpha:1]) setFill];
      [p fill];
      letter(m, x, H * .38 + 5,
             hall->down(m) ? [NSColor colorWithWhite:.1 alpha:1] : [NSColor colorWithWhite:.85 alpha:1]);
    }
}
- (int)keyAt:(NSEvent*)e {
  NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
  double W = self.bounds.size.width / WHITES, H = self.bounds.size.height;
  if (p.x < 0 || p.x >= W * WHITES || p.y < 0 || p.y > H) return -1;
  int n = (int)lround(p.x / W);
  if (p.y > H * .38 && n > 0 && n < WHITES && fabs(p.x - n * W) < W * .3) {
    int s = (n - 1) % 7;
    if (s != 2 && s != 6) return [self white:n - 1] + 1;
  }
  return [self white:std::min(WHITES - 1, (int)(p.x / W))];
}
- (void)press:(int)m {
  if (m == _mouse) return;
  if (_mouse >= 0) hall->key(_mouse, false);
  _mouse = m;
  if (m >= 0) hall->key(m, true);
  self.needsDisplay = YES;
}
- (void)mouseDown:(NSEvent*)e {
  [self press:[self keyAt:e]];
}
- (void)mouseDragged:(NSEvent*)e {
  [self press:[self keyAt:e]];
}
- (void)mouseUp:(NSEvent*)e {
  [self press:-1];
}
- (BOOL)acceptsFirstMouse:(NSEvent*)e {
  return YES;
}
@end

// ---------------------------------------------------------------- scale of the force colours
@interface Scale : NSView
@end
@implementation Scale
- (instancetype)init {
  self = [super initWithFrame:NSZeroRect];
  self.translatesAutoresizingMaskIntoConstraints = NO;
  [self.heightAnchor constraintEqualToConstant:6].active = YES;
  broad(self, 120);
  return self;
}
- (void)drawRect:(NSRect)r {
  NSGradient* g =
      [[NSGradient alloc] initWithColorsAndLocations:[NSColor colorWithSRGBRed:.16 green:.40 blue:.75 alpha:1], 0.0,
                                                     [NSColor colorWithSRGBRed:.26 green:.62 blue:.82 alpha:1], .25,
                                                     [NSColor colorWithSRGBRed:.91 green:.56 blue:.26 alpha:1], .5,
                                                     [NSColor colorWithSRGBRed:1 green:.72 blue:.35 alpha:1], .75,
                                                     [NSColor colorWithSRGBRed:1 green:.87 blue:.61 alpha:1], 1.0, nil];
  [g drawInBezierPath:[NSBezierPath bezierPathWithRoundedRect:self.bounds xRadius:3 yRadius:3] angle:0];
}
@end

@interface Plate : NSView
@end  // the ground of the controls: a click between two buttons is no click on the church
@implementation Plate
- (void)mouseDown:(NSEvent*)e {
}
- (void)mouseDragged:(NSEvent*)e {
}
- (void)mouseUp:(NSEvent*)e {
}
- (void)scrollWheel:(NSEvent*)e {
}
@end

// ---------------------------------------------------------------- titles over the picture
@interface Cards : NSView {
 @public
  Moment m;
  float lift;
}
@end
@implementation Cards
- (BOOL)isFlipped {
  return NO;
}
- (NSView*)hitTest:(NSPoint)p {
  return nil;
}
- (void)drawRect:(NSRect)r {
  if (m.end > 0 || m.said > 0)
    drawCards(NSGraphicsContext.currentContext.CGContext, self.bounds.size.width, self.bounds.size.height, m, lift);
}
@end

// while the church is not ready, no click goes through
@interface Veil : NSView {
 @public
  float done;
  NSString* what;
  BOOL gone;
}
@end
@implementation Veil
- (NSView*)hitTest:(NSPoint)p {
  return gone ? nil : self;
}
- (void)mouseDown:(NSEvent*)e {
}
- (void)mouseDragged:(NSEvent*)e {
}
- (void)mouseUp:(NSEvent*)e {
}
- (void)scrollWheel:(NSEvent*)e {
}
- (void)magnifyWithEvent:(NSEvent*)e {
}
- (void)drawRect:(NSRect)r {  // the title stands where the film shows it, so that only the black gives way
  [NSColor.blackColor setFill];
  NSRectFill(self.bounds);
  const CGPoint p =
      drawTitle(NSGraphicsContext.currentContext.CGContext, self.bounds.size.width, self.bounds.size.height);
  NSRect t = NSMakeRect(p.x, p.y - 34, 240, 2);
  [[NSColor colorWithWhite:1 alpha:.16] setFill];
  NSRectFill(t);
  t.size.width *= done;
  [gold() setFill];
  NSRectFill(t);
  [(what ?: @"") drawInRect:NSMakeRect(p.x, p.y - 62, 400, 20)
             withAttributes:@{
               NSFontAttributeName : [NSFont systemFontOfSize:13],
               NSForegroundColorAttributeName : [NSColor colorWithWhite:.62 alpha:1]
             }];
}
@end

// ---------------------------------------------------------------- everything on top of the picture
@implementation Sight {
  Live* _live;
  CAMetalLayer* _metal;
  Speaker* _sound;
  Report _r;
  NSTimer* _timer;
  double _moved, _hintAt, _shownAt;
  BOOL _hidden, _shown, _dragged, _cursorAway;
  NSPoint _press;
  int _open;
  NSGlassEffectView *_bar, *_card, *_tag, *_hint;
  NSSegmentedControl* _modes;
  NSView* _pages[PANELS];
  NSArray* _cardEdges;
  Cards* _cards;
  Veil* _veil;
  CAShapeLayer* _lead;
  Reel* _reel;
  NSButton *_playFilm, *_playWork, *_playFall, *_take, *_walk;
  NSTextField *_shot, *_time, *_workText, *_workShare, *_fallText, *_echo, *_name, *_what, *_load, *_hintText, *_hour,
      *_day, *_forcesWait;
  NSPopUpButton* _which;
  NSSlider *_work, *_fall, *_slice, *_light[6];
  NSSwitch *_forces, *_cut, *_music, *_waves;
  NSSegmentedControl* _rate;
  NSStackView* _fallRow;
  Keys* _keys;
  NSMutableArray<NSButton*>* _stops;
}
- (instancetype)initWithLive:(Live*)live layer:(CAMetalLayer*)layer sound:(Speaker*)sound {
  self = [super initWithFrame:NSMakeRect(0, 0, 1280, 720)];
  _live = live;
  _metal = layer;
  _sound = sound;
  self.wantsLayer = YES;
  self.layer = [CALayer layer];
  self.layer.backgroundColor = NSColor.blackColor.CGColor;
  [self.layer addSublayer:layer];
  _open = -1;
  _moved = CACurrentMediaTime();
  [self addTrackingArea:[[NSTrackingArea alloc]
                            initWithRect:NSZeroRect
                                 options:NSTrackingMouseMoved | NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect
                                   owner:self
                                userInfo:nil]];
  _lead = [CAShapeLayer layer];
  _lead.fillColor = nil;
  _lead.strokeColor = [NSColor colorWithWhite:1 alpha:.85].CGColor;
  _lead.lineWidth = 1.25;
  [self.layer addSublayer:_lead];
  _cards = [Cards new];
  _cards.translatesAutoresizingMaskIntoConstraints = NO;
  [self addSubview:_cards];
  [self fill:_cards];
  [self makeBar];
  [self makePages];
  [self makeTag];
  _veil = [Veil new];
  _veil.translatesAutoresizingMaskIntoConstraints = NO;
  [self addSubview:_veil];
  [self fill:_veil];
  _bar.alphaValue = _card.alphaValue = 0;
  _bar.hidden = _card.hidden = _hint.hidden = YES;
  _timer = [NSTimer timerWithTimeInterval:1 / 60. target:self selector:@selector(refresh) userInfo:nil repeats:YES];
  [NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
  return self;
}
- (void)fill:(NSView*)v {
  [NSLayoutConstraint activateConstraints:@[
    [v.leadingAnchor constraintEqualToAnchor:self.leadingAnchor],
    [v.trailingAnchor constraintEqualToAnchor:self.trailingAnchor],
    [v.topAnchor constraintEqualToAnchor:self.topAnchor], [v.bottomAnchor constraintEqualToAnchor:self.bottomAnchor]
  ]];
}
- (NSGlassEffectView*)glass:(NSView*)content radius:(CGFloat)r inset:(NSEdgeInsets)e {
  NSGlassEffectView* g = [NSGlassEffectView new];
  g.translatesAutoresizingMaskIntoConstraints = NO;
  g.cornerRadius = r;
  g.tintColor = [NSColor colorWithWhite:.05 alpha:.42];
  Plate* box = [Plate new];
  box.translatesAutoresizingMaskIntoConstraints = NO;
  [box addSubview:content];
  [NSLayoutConstraint activateConstraints:@[
    [content.leadingAnchor constraintEqualToAnchor:box.leadingAnchor constant:e.left],
    [content.trailingAnchor constraintEqualToAnchor:box.trailingAnchor constant:-e.right],
    [content.topAnchor constraintEqualToAnchor:box.topAnchor constant:e.top],
    [content.bottomAnchor constraintEqualToAnchor:box.bottomAnchor constant:-e.bottom]
  ]];
  g.contentView = box;
  [self addSubview:g];
  return g;
}
- (void)makeBar {
  __weak Sight* me = self;
  Live* live = _live;
  NSArray* names = @[ @"Film", @"Build", @"Light", @"Weight", @"Sound" ];
  NSArray* icons = @[ @"film", @"hammer.fill", @"sun.max.fill", @"arrow.down.to.line.compact", @"music.note" ];
  _modes = [NSSegmentedControl segmentedControlWithLabels:names
                                             trackingMode:NSSegmentSwitchTrackingSelectOne
                                                   target:nil
                                                   action:nil];
  for (int i = 0; i < PANELS; i++) {
    [_modes setImage:symbol(icons[i], 13) forSegment:i];
    [_modes setImageScaling:NSImageScaleNone forSegment:i];
    [_modes setWidth:88 forSegment:i];
  }
  _modes.controlSize = NSControlSizeLarge;
  _modes.refusesFirstResponder = YES;
  _modes.selectedSegment = 0;
  on(_modes, ^(id s) { [me choose:(int)((NSSegmentedControl*)s).selectedSegment]; });
  NSPopUpButton* where = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:YES];
  where.bezelStyle = NSBezelStyleGlass;
  where.controlSize = NSControlSizeLarge;
  where.refusesFirstResponder = YES;
  [where addItemWithTitle:@"Places"];
  for (auto& p : places()) [where addItemWithTitle:@(p.name)];
  on(where, ^(id s) {
    int k = (int)((NSPopUpButton*)s).indexOfSelectedItem - 1;
    if (k >= 0) {
      live->tell([k](World& w) { w.go = k; });
      [me hint:nil];
    }
  });
  _walk = button(nil, @"figure.walk", ^{
    live->tell([](World& w) {
      w.walks = !w.walks;
      w.leave();
    });
  });
  _walk.toolTip = @"Walk or fly (G)";
  [_walk setButtonType:NSButtonTypePushOnPushOff];
  NSButton* shot = button(nil, @"camera.fill", ^{ [me picture]; });
  shot.toolTip = @"Save a picture (P)";
  NSButton* help = button(nil, @"questionmark", ^{ [me help]; });
  help.toolTip = @"Keys";
  _bar = [self glass:row(@[ _modes, where, _walk, shot, help ], 8) radius:27 inset:NSEdgeInsetsMake(9, 11, 9, 11)];
  [NSLayoutConstraint activateConstraints:@[
    [_bar.centerXAnchor constraintEqualToAnchor:self.centerXAnchor],
    [_bar.bottomAnchor constraintEqualToAnchor:self.bottomAnchor constant:-22]
  ]];
}
- (void)makePages {
  __weak Sight* me = self;
  Live* live = _live;
  const CGFloat W = 660;
  {  // film
    _playFilm = button(nil, @"pause.fill", ^{ [me space]; });
    _shot = text(@"", serif(17), NSColor.labelColor);
    _time = figure(@"");
    _which = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
    _which.bezelStyle = NSBezelStyleGlass;
    _which.refusesFirstResponder = YES;
    _which.autoenablesItems = NO;
    [_which addItemsWithTitles:@[ @"The building of the church", @"Without the flying buttresses" ]];
    on(_which, ^(id s) {
      int k = (int)((NSPopUpButton*)s).indexOfSelectedItem;
      live->tell([k](World& w) {
        w.reel = k;
        w.goFilm = 0;
        w.plays = true;
      });
    });
    _reel = [Reel new];
    _reel->live = live;
    broad(_reel, W);
    NSView* gap = [NSView new];
    [gap setContentHuggingPriority:1 forOrientation:NSLayoutConstraintOrientationHorizontal];
    NSStackView* top = row(@[ _playFilm, _shot, gap, _time, _which ], 12);
    broad(top, W);
    _pages[P_FILM] = column(@[ top, _reel ], 8);
  }
  {  // build
    _playWork = button(nil, @"play.fill", ^{ [me space]; });
    _work = slider(0, 1, 480, @"State of the work", ^(double v) {
      live->tell([v](World& w) {
        w.work = v >= .999 ? 2 : (float)v;
        w.building = false;
      });
    });
    _workShare = figure(@"");
    _workText = small(@"");
    _pages[P_BUILD] = column(@[ row(@[ _playWork, _work, _workShare ], 14), _workText ], 8);
  }
  {  // light
    static const char* N[] = {"Time", "Clouds", "Mist", "Day", "Candles", "Snow"};
    static const double LO[] = {3.5, 0, 0, 1, 0, 0}, HI[] = {23.5, 1, 1, 365, 2, 1};
    NSMutableArray* cols = [NSMutableArray new];
    _hour = figure(@"");
    _day = figure(@"");
    for (int c = 0; c < 2; c++) {
      NSMutableArray* rows = [NSMutableArray new];
      for (int i = 0; i < 3; i++) {
        int k = c * 3 + i;
        NSTextField* l = small(@(N[k]));
        broad(l, 54);
        _light[k] = slider(LO[k], HI[k], 168, @(N[k]), ^(double v) {
          float x = (float)v;
          live->tell([k, x](World& w) {
            w.lit = true;
            if (!k) w.hourTo = -1;
            (k == 0   ? w.sky.hour
             : k == 1 ? w.sky.cloud
             : k == 2 ? w.sky.haze
             : k == 3 ? w.sky.day
             : k == 4 ? w.sky.candles
                      : w.sky.snow) = x;
          });
        });
        NSTextField* v = k == 0 ? _hour : k == 3 ? _day : figure(@"");
        broad(v, 62);
        [rows addObject:row(@[ l, _light[k], v ], 10)];
      }
      [cols addObject:column(rows, 11)];
    }
    NSStackView* s = row(cols, 26);
    _pages[P_LIGHT] = s;
  }
  {  // weight
    _forces = toggle(@"Show the forces", ^(BOOL v) {
      live->tell([v](World& w) {
        w.forces = v;
        if (v && w.work < 1.5f) {
          w.building = true;
          w.pace = .35f;
        }
      });
    });
    _cut = toggle(@"Slice", ^(BOOL v) {
      live->tell([v](World& w) {
        w.slice = v;
        if (v) w.forces = true;
      });
    });
    _slice = slider(-58, 44, 170, @"Place of the slice", ^(double v) {
      live->tell([v](World& w) {
        w.sliceX = (float)v;
        w.slice = w.forces = true;
      });
    });
    NSStackView* a = row(
        @[
          _forces, text(@"Forces", [NSFont systemFontOfSize:13 weight:NSFontWeightMedium], NSColor.labelColor),
          small(@"100 kg"), [Scale new], small(@"250 t"), [NSView new], _cut,
          text(@"Slice", [NSFont systemFontOfSize:13 weight:NSFontWeightMedium], NSColor.labelColor), _slice
        ],
        10);
    [a setCustomSpacing:20 afterView:a.views[1]];
    broad(a, W);
    _take = button(@"Take the flying buttresses away", @"hammer.fill", ^{ [me take]; });
    _playFall = button(nil, @"pause.fill", ^{ [me space]; });
    _fall = slider(-Fall::LEAVE, 17, 240, @"Time of the fall", ^(double v) {
      live->tell([v](World& w) {
        w.fall = (float)v;
        w.falls = false;
      });
    });
    _fallText = figure(@"0.0 s");
    broad(_fallText, 44);
    _rate = [NSSegmentedControl segmentedControlWithLabels:@[ @"\u00bc", @"\u00bd", @"1" ]
                                              trackingMode:NSSegmentSwitchTrackingSelectOne
                                                    target:nil
                                                    action:nil];
    _rate.selectedSegment = 2;
    _rate.refusesFirstResponder = YES;
    _rate.accessibilityLabel = @"Speed";
    on(_rate, ^(id s) {
      static const float R[] = {.25f, .5f, 1};
      float v = R[((NSSegmentedControl*)s).selectedSegment];
      live->tell([v](World& w) { w.rate = v; });
    });
    _fallRow = row(@[ _playFall, _fall, _fallText, _rate ], 12);
    NSStackView* b = row(@[ _take, _fallRow ], 16);
    broad(b, W);
    _pages[P_WEIGHT] = column(@[ a, b ], 13);
  }
  {  // sound
    _music = toggle(@"Choir and organ play", ^(BOOL v) { live->tell([v](World& w) { w.music = v; }); });
    _echo = figure(@"");
    struct S {
      const char* n;
      int bit;
    };
    static const S STOP[] = {{"Bourdon 16", BOURDON16},   {"Flute 8", BOURDON8},   {"Flute 4", FLUTE4},
                             {"Principal 8", PRINCIPAL8}, {"Octave 4", OCTAVE4},   {"Fifteenth 2", SUPER2},
                             {"Mixture", MIXTURE},        {"Gamba 8", GAMBA8},     {"Celeste 8", CELESTE8},
                             {"Trumpet 8", TRUMPET8},     {"Clarion 4", CLARION4}, {"Bombarde 16", BOMBARDE16}};
    _stops = [NSMutableArray new];
    NSMutableArray* lines = [NSMutableArray new];
    for (int l = 0; l < 2; l++) {
      NSMutableArray* v = [NSMutableArray new];
      for (int i = 0; i < 6; i++) {
        const S& s = STOP[l * 6 + i];
        NSButton* b = button(@(s.n), nil, ^{ [me pull]; }, 24);
        [b setButtonType:NSButtonTypePushOnPushOff];
        b.tag = s.bit;
        broad(b, 103);
        if (s.bit == BOURDON8 || s.bit == PRINCIPAL8 || s.bit == OCTAVE4 || s.bit == BOURDON16)
          b.state = NSControlStateValueOn;
        [v addObject:b];
        [_stops addObject:b];
      }
      [lines addObject:row(v, 8)];
    }
    _keys = [Keys new];
    _keys->hall = _sound.hall;
    broad(_keys, W);
    NSView* gap = [NSView new];
    [gap setContentHuggingPriority:1 forOrientation:NSLayoutConstraintOrientationHorizontal];
    _waves = toggle(@"Show the sound", ^(BOOL v) { live->tell([v](World& w) { w.waves = v; }); });
    NSFont* f = [NSFont systemFontOfSize:13 weight:NSFontWeightMedium];
    NSStackView* top = row(
        @[
          _music, text(@"Choir and organ play", f, NSColor.labelColor), _waves,
          text(@"Show the sound", f, NSColor.labelColor), small(@"18 times slower"), gap, _echo
        ],
        10);
    [top setCustomSpacing:24 afterView:top.views[1]];
    broad(top, W);
    _pages[P_SOUND] = column(@[ top, lines[0], lines[1], _keys ], 9);
    [self pull];
  }
  NSView* holder = [NSView new];
  holder.translatesAutoresizingMaskIntoConstraints = NO;
  _card = [self glass:holder radius:24 inset:NSEdgeInsetsMake(16, 20, 15, 20)];
  [NSLayoutConstraint activateConstraints:@[
    [_card.centerXAnchor constraintEqualToAnchor:self.centerXAnchor],
    [_card.bottomAnchor constraintEqualToAnchor:_bar.topAnchor constant:-12]
  ]];
  [self show:P_FILM];
}
- (void)makeTag {
  _name = text(@"", serif(16, NSFontWeightMedium), NSColor.labelColor);
  _what = small(@"");
  _load = text(@"", [NSFont systemFontOfSize:12 weight:NSFontWeightSemibold], gold());
  _tag = [self glass:column(@[ _name, _what, _load ], 3) radius:14 inset:NSEdgeInsetsMake(10, 14, 11, 14)];
  _tag.translatesAutoresizingMaskIntoConstraints = YES;
  _tag.hidden = YES;
  _hintText = text(@"", [NSFont systemFontOfSize:13 weight:NSFontWeightMedium], NSColor.labelColor);
  _hint = [self glass:_hintText radius:17 inset:NSEdgeInsetsMake(8, 16, 9, 16)];
  [NSLayoutConstraint activateConstraints:@[
    [_hint.centerXAnchor constraintEqualToAnchor:self.centerXAnchor],
    [_hint.topAnchor constraintEqualToAnchor:self.topAnchor constant:40]
  ]];
  _hint.alphaValue = 0;
}
- (void)show:(int)p {
  if (p == _open) return;
  _open = p;
  NSView* holder = [_card.contentView.subviews firstObject];
  for (NSView* v in holder.subviews.copy) [v removeFromSuperview];
  NSView* v = _pages[p];
  [holder addSubview:v];
  [NSLayoutConstraint activateConstraints:@[
    [v.leadingAnchor constraintEqualToAnchor:holder.leadingAnchor],
    [v.trailingAnchor constraintEqualToAnchor:holder.trailingAnchor],
    [v.topAnchor constraintEqualToAnchor:holder.topAnchor], [v.bottomAnchor constraintEqualToAnchor:holder.bottomAnchor]
  ]];
  if (p != P_SOUND) _sound.hall->silence();
}

// ---------------------------------------------------------------- wishes
- (void)choose:(int)p {
  _live->tell([p](World& w) {
    // the other panels need the whole church: it rises quickly, and the day breaks
    w.goPanel = -1;
    w.goFilm = -1;
    if (p == w.panel) return;
    if (p == P_FILM) {
      w.goPanel = P_FILM;
      w.goFilm = w.film;
      w.plays = true;
      w.taken = false;
      w.forces = false;
      return;
    }
    const bool film = w.panel == P_FILM;
    w.panel = p;
    if (film) w.falls = false;
    if (w.work < 1.5f && p != P_BUILD && (film || p == P_WEIGHT)) {
      w.building = true;
      w.pace = .35f;
      w.sky.candles = 1;
      if (w.sky.hour < 8 || w.sky.hour > 18) w.hourTo = w.sky.hour > 18 ? 16 : 10;
    }
    if (p == P_WEIGHT && !w.taken) w.forces = true;
    if (p != P_WEIGHT) w.forces = w.slice = false;
  });
}
- (void)take {
  _live->tell([](World& w) {
    if (w.taken) {
      w.taken = w.falls = false;
      return;
    }
    w.taken = w.falls = true;
    w.fall = -Fall::LEAVE;
    w.forces = w.slice = false;
    w.work = 2;
    if (w.eye.x > -8 || w.eye.x < -56 || fabsf(w.eye.z) > 34) { w.go = 1; }
  });
}
- (void)pull {
  uint32_t m = 0;
  for (NSButton* b in _stops)
    if (b.state == NSControlStateValueOn) m |= 1u << b.tag;
  _sound.hall->draw(m);
}
- (void)space {
  const float end = _r.fallLength;
  _live->tell([end](World& w) {
    if (w.panel == P_FILM) w.plays = !w.plays;
    else if (w.taken && w.panel != P_BUILD) {
      w.falls = !w.falls;
      if (w.falls && w.fall > end - .1f) w.fall = -Fall::LEAVE;
    } else if (w.work < 1.5f) {
      w.building = !w.building;
      w.pace = 1 / 80.f;
    } else if (w.panel == P_BUILD) {
      w.work = 0;
      w.building = true;
      w.forces = false;
      w.pace = 1 / 80.f;
    }
  });
}
- (void)picture {
  NSString* d = [[NSSearchPathForDirectoriesInDomains(NSPicturesDirectory, NSUserDomainMask, YES) firstObject]
      stringByAppendingPathComponent:@"Keystone"];
  [NSFileManager.defaultManager createDirectoryAtPath:d withIntermediateDirectories:YES attributes:nil error:nil];
  NSDateFormatter* f = [NSDateFormatter new];
  f.dateFormat = @"yyyy-MM-dd HH.mm.ss";
  _live->picture(
      [d stringByAppendingPathComponent:[NSString stringWithFormat:@"Keystone %@.png", [f stringFromDate:NSDate.date]]]
          .UTF8String);
}
- (void)hint:(NSString*)s {
  static BOOL once;
  if (!s) {
    if (once) return;
    once = YES;
    s = @"Drag to look    W A S D to move    Q E down and up    Click a stone to ask about it";
  }
  _hintText.stringValue = s;
  _hintAt = CACurrentMediaTime();
}
- (void)help {
  NSAlert* a = [NSAlert new];
  a.messageText = @"Keys";
  a.informativeText =
      @"Drag\tlook\nW A S D or arrows\tmove\nQ E\tdown and up\nShift\tfaster\nPinch\tzoom\nClick\task about a "
      @"stone\nSpace\tplay or pause\nG\twalk or fly\n1 to 5\tpanels\nP\tsave a picture\nH\thide the "
      @"interface\nM\tmute\nIn Sound: A to ; play, Z X change the octave, arrows move";
  [a beginSheetModalForWindow:self.window completionHandler:nil];
}

// ---------------------------------------------------------------- hands
- (BOOL)acceptsFirstResponder {
  return YES;
}
- (BOOL)acceptsFirstMouse:(NSEvent*)e {
  return YES;
}
- (void)awake {
  _moved = CACurrentMediaTime();
  if (_cursorAway) {
    [NSCursor unhide];
    _cursorAway = NO;
  }
}
- (void)mouseMoved:(NSEvent*)e {
  [self awake];
}
- (void)mouseDown:(NSEvent*)e {
  [self awake];
  _press = e.locationInWindow;
  _dragged = NO;
  [self.window makeFirstResponder:self];
}
- (void)leave {
  _live->tell([](World& w) { w.leave(); });
}
- (void)mouseDragged:(NSEvent*)e {
  [self awake];
  if (!_dragged) {
    if (hypot(e.locationInWindow.x - _press.x, e.locationInWindow.y - _press.y) < 4) return;
    _dragged = YES;
    [self leave];
  }
  float dx = e.deltaX, dy = e.deltaY, h = self.bounds.size.height;
  _live->tell([dx, dy, h](World& w) {
    float k = w.fov * PI / 180 / h * 1.15f;
    w.yawTo -= dx * k;
    w.pitchTo = clampf(w.pitchTo + dy * k, -1.5f, 1.5f);
  });
}
- (void)mouseUp:(NSEvent*)e {
  if (_dragged) return;
  NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
  f2 at = v2(p.x / self.bounds.size.width, 1 - p.y / self.bounds.size.height);
  if (_r.w.panel == P_FILM) [self space];
  else _live->tell([at](World& w) { w.pick = at; });
}
- (void)scrollWheel:(NSEvent*)e {
  [self awake];
  if (_r.w.panel == P_FILM) return;
  _live->scroll.fetch_add((float)(e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? 1 : 12)));
}
- (void)magnifyWithEvent:(NSEvent*)e {
  [self awake];
  [self leave];
  float k = 1 - e.magnification;
  _live->tell([k](World& w) { w.fovTo = clampf(w.fovTo * k, 12, 95); });
}
static uint32_t moveOf(unsigned short k, bool letters) {
  switch (k) {
    case 126: return Live::AHEAD;
    case 125: return Live::BACK;
    case 123: return Live::LEFT;
    case 124: return Live::RIGHT;
  }
  if (letters) switch (k) {
      case 13: return Live::AHEAD;
      case 1: return Live::BACK;
      case 0: return Live::LEFT;
      case 2: return Live::RIGHT;
      case 14: return Live::UP;
      case 12: return Live::DOWN;
    }
  return 0;
}
static int noteOf(unsigned short k) {
  static const unsigned short C[] = {0, 13, 1, 14, 2, 3, 17, 5, 16, 4, 32, 38, 40, 31, 37, 35, 41};
  for (int i = 0; i < 17; i++)
    if (C[i] == k) return i;
  return -1;
}
- (void)keyDown:(NSEvent*)e {
  if (e.modifierFlags & NSEventModifierFlagCommand) {
    [super keyDown:e];
    return;
  }
  if (_veil) return;
  const unsigned short k = e.keyCode;
  const bool organ = _open == P_SOUND;
  if (uint32_t m = moveOf(k, !organ)) {
    _live->held |= m;
    if (!e.isARepeat) [self leave];
    return;
  }
  if (e.isARepeat) return;
  if (organ) {
    int n = noteOf(k);
    if (n >= 0) {
      _sound.hall->key(60 + _keys->octave * 12 + n, true);
      _keys.needsDisplay = YES;
      return;
    }
    if (k == 6 || k == 7) {
      _sound.hall->silence();
      _keys->octave = std::clamp(_keys->octave + (k == 7 ? 1 : -1), -2, 1);
      _keys.needsDisplay = YES;
      return;
    }
  }
  switch (k) {
    case 49:
      [self space];
      [self awake];
      break;
    case 18:
    case 19:
    case 20:
    case 21:
      [self choose:k - 18];
      [self awake];
      break;
    case 23:
      [self choose:4];
      [self awake];
      break;
    case 5:
      _live->tell([](World& w) {
        w.walks = !w.walks;
        w.leave();
      });
      break;
    case 4: _hidden = !_hidden; break;
    case 35: [self picture]; break;
    case 46: _sound.mute = !_sound.mute; break;
    case 3: [self.window toggleFullScreen:nil]; break;
    case 53:
      if (self.window.styleMask & NSWindowStyleMaskFullScreen) [self.window toggleFullScreen:nil];
      break;
    default: [super keyDown:e];
  }
}
- (void)keyUp:(NSEvent*)e {
  if (uint32_t m = moveOf(e.keyCode, true)) _live->held &= ~m;
  int n = noteOf(e.keyCode);
  if (n >= 0) {
    _sound.hall->key(60 + _keys->octave * 12 + n, false);
    _keys.needsDisplay = YES;
  }
}
- (void)flagsChanged:(NSEvent*)e {
  if (e.modifierFlags & NSEventModifierFlagCommand) {
    _live->held = 0;
    _sound.hall->silence();
    _keys.needsDisplay = YES;
    return;
  }
  if (e.modifierFlags & NSEventModifierFlagShift) _live->held |= Live::FAST;
  else _live->held &= ~(uint32_t)Live::FAST;
}
- (void)viewDidMoveToWindow {
  if (!self.window) return;
  [NSNotificationCenter.defaultCenter addObserver:self
                                         selector:@selector(rest)
                                             name:NSWindowDidResignKeyNotification
                                           object:self.window];
  [self.window makeFirstResponder:self];
  [self sizes];
}
- (void)rest {
  _live->held = 0;
  _sound.hall->silence();
  [self awake];
}
- (void)layout {
  [super layout];
  [self sizes];
}
- (void)viewDidChangeBackingProperties {
  [super viewDidChangeBackingProperties];
  [self sizes];
}
- (void)sizes {
  CGFloat s = self.window.backingScaleFactor ?: 1;
  [CATransaction begin];
  [CATransaction setDisableActions:YES];
  _metal.frame = self.bounds;
  _metal.contentsScale = s;
  _lead.frame = self.bounds;
  [CATransaction commit];
  NSSize z = self.bounds.size;
  double w = z.width * s, h = z.height * s, k = std::min(1.0, 3840 / std::max(w, h * 16 / 9));
  if (w > 64 && h > 64) _live->size((int)(w * k), (int)(h * k));
}

// ---------------------------------------------------------------- what the world says
static void setText(NSTextField* t, NSString* s) {
  if (![t.stringValue isEqualToString:s]) t.stringValue = s;
}
static void setSymbol(NSButton* b, NSString* n) {
  if (![b.identifier isEqualToString:n]) {
    b.identifier = n;
    b.image = symbol(n);
  }
}
- (void)refresh {
  const int from = _r.w.panel;
  _r = _live->report();
  const World& w = _r.w;
  if (from == P_FILM && w.panel != P_FILM) [self hint:nil];
  const double t = CACurrentMediaTime();
  if (_veil) {
    _veil->done += (_live->loaded - _veil->done) * .12f;
    _veil->what = @(_live->loading.load());
    _veil.needsDisplay = YES;
    if (_r.ready) {
      Veil* v = _veil;
      _veil = nil;
      v->gone = YES;
      _moved = -100;
      [NSAnimationContext
          runAnimationGroup:^(NSAnimationContext* c) {
            c.duration = 1.2;
            v.animator.alphaValue = 0;
          }
          completionHandler:^{ [v removeFromSuperview]; }];
    }
    return;
  }
  const bool film = w.panel == P_FILM, held = NSEvent.pressedMouseButtons != 0,
             show = !_hidden && (!film || !w.plays || t - _moved < 2.6 || held);
  if (show != _shown) {
    _shown = show;
    _shownAt = t;
    if (show) _bar.hidden = _card.hidden = NO;
    [NSAnimationContext runAnimationGroup:^(NSAnimationContext* c) {
      c.duration = show ? .18 : .5;
      _bar.animator.alphaValue = _card.animator.alphaValue = show ? 1 : 0;
    }];
  }
  if (!show && !_bar.hidden && t - _shownAt > .7) _bar.hidden = _card.hidden = YES;
  if (!show && film && !_cursorAway && self.window.isKeyWindow && t - _moved > 2.6) {
    [NSCursor hide];
    _cursorAway = YES;
  }
  if (_modes.selectedSegment != w.panel && w.goPanel < 0) _modes.selectedSegment = w.panel;
  [self show:w.goPanel >= 0 ? w.goPanel : w.panel];
  _walk.state = w.walks ? NSControlStateValueOn : NSControlStateValueOff;
  Moment m = film ? (w.reel ? theFall() : theFilm()).at(w.film) : Moment();
  const float lift = (float)_bar.alphaValue * 130, was = _cards->lift;
  _cards->lift += (lift - was) * .25f;
  if (_cards->m.end != m.end || _cards->m.said != m.said || (m.said > 0 && fabsf(lift - was) > .5f)) {
    _cards->m = m;
    _cards.needsDisplay = YES;
  }
  if (film) {
    setSymbol(_playFilm, w.plays ? @"pause.fill" : @"play.fill");
    setText(_shot, @(_r.shot.c_str()));
    setText(_time, [NSString stringWithFormat:@"%@ / %@", clockOf(w.film), clockOf(_r.length)]);
    if (_which.indexOfSelectedItem != w.reel && !held) [_which selectItemAtIndex:w.reel];
    [_which itemAtIndex:1].enabled = _r.fall;
    if (_reel->reel != w.reel || fabs(_reel->at - w.film) > .05) {
      _reel->reel = w.reel;
      if (!held) _reel->at = w.film;
      _reel.needsDisplay = YES;
    }
  }
  if (_open == P_BUILD) {
    setSymbol(_playWork, w.building ? @"pause.fill" : @"play.fill");
    if (!held) _work.doubleValue = std::min(1.f, w.work);
    setText(_workShare, [NSString stringWithFormat:@"%.0f %%", 100.0 * _r.laid / std::max(1u, _r.stones)]);
    setText(_workText,
            [NSString stringWithFormat:@"%@ of %@ stones are laid", thousands(_r.laid), thousands(_r.stones)]);
  }
  if (_open == P_LIGHT) {
    double v[] = {w.sky.hour, w.sky.cloud, w.sky.haze, w.sky.day, w.sky.candles, w.sky.snow};
    if (!held)
      for (int i = 0; i < 6; i++) _light[i].doubleValue = v[i];
    int q = (int)(w.sky.hour * 60 + .5);
    setText(_hour, [NSString stringWithFormat:@"%d:%02d", q / 60, q % 60]);
    static const char* M[] = {"Jan", "Feb", "Mar", "Apr", "May", "June", "July", "Aug", "Sept", "Oct", "Nov", "Dec"};
    static const int D[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};
    int d = std::clamp((int)w.sky.day - 1, 0, 364), k = 0;
    while (d >= D[k + 1]) k++;
    setText(_day, [NSString stringWithFormat:@"%d %s", d - D[k] + 1, M[k]]);
  }
  if (_open == P_WEIGHT) {
    if (!held) {
      _forces.state = w.forces;
      _cut.state = w.slice;
      _slice.doubleValue = w.sliceX;
      _fall.maxValue = std::max(1.f, _r.fallLength);
      _fall.doubleValue = w.fall;
    }
    _forces.enabled = _cut.enabled = _slice.enabled = _r.forces;
    _take.enabled = _r.fall;
    NSString* s = w.taken   ? @"Put them back"
                  : _r.fall ? @"Take the flying buttresses away"
                            : @"The fall is being prepared";
    if (![_take.title isEqualToString:s]) {
      _take.title = s;
      _take.image = symbol(w.taken ? @"arrow.uturn.backward" : @"hammer.fill");
    }
    _fallRow.hidden = !w.taken;
    setSymbol(_playFall, w.falls ? @"pause.fill" : @"play.fill");
    setText(_fallText, [NSString stringWithFormat:@"%.1f s", w.fall]);
  }
  if (_open == P_SOUND) {
    if (!held) {
      _music.state = w.music;
      _waves.state = w.waves;
    }
    setText(_echo, _r.echo > .15f
                       ? [NSString stringWithFormat:_r.inside ? @"Echo here: %.1f s" : @"Echo inside: %.1f s", _r.echo]
                       : @"No echo here");
  }
  // what cannot be seen cannot be clicked
  [self place:_r.tag];
  if (_r.note.size()) {
    setText(_hintText, @(_r.note.c_str()));
    _hintAt = t;
  }
  const float a = t - _hintAt < 6 && _hintAt > 0 ? 1 : 0;
  if (_hint.alphaValue != a) _hint.alphaValue += (a - _hint.alphaValue) * .15;
  if (fabs(_hint.alphaValue - a) < .02) _hint.alphaValue = a;
  _hint.hidden = _hint.alphaValue < .01;
}
- (void)place:(const Tag&)q {
  const bool on = q.on && q.at.x > -.05f && q.at.x < 1.05f && q.at.y > -.05f && q.at.y < 1.05f;
  if (_tag.hidden == on) {
    _tag.hidden = !on;
    if (!on) _lead.path = nil;
  }
  if (!on) return;
  setText(_name, @(q.name.c_str()));
  setText(_what, @(q.what.c_str()));
  setText(_load, @(q.load.c_str()));
  _what.hidden = q.what.empty();
  _load.hidden = q.load.empty();
  NSSize z = _tag.contentView.fittingSize;
  double W = self.bounds.size.width, H = self.bounds.size.height, x = q.at.x * W, y = (1 - q.at.y) * H;
  bool left = x + 46 + z.width > W - 20;
  NSRect f =
      NSMakeRect(left ? x - 46 - z.width : x + 46, std::clamp(y + 26, 20.0, H - z.height - 20), z.width, z.height);
  _tag.frame = NSIntegralRect(f);
  CGMutablePathRef p = CGPathCreateMutable();
  CGPathAddEllipseInRect(p, nil, CGRectMake(x - 4, y - 4, 8, 8));
  double ex = left ? NSMaxX(f) : f.origin.x, ey = f.origin.y + z.height / 2, dx = ex - x, dy = ey - y,
         l = hypot(dx, dy);
  if (l > 6) {
    CGPathMoveToPoint(p, nil, x + dx / l * 4, y + dy / l * 4);
    CGPathAddLineToPoint(p, nil, ex, ey);
  }
  [CATransaction begin];
  [CATransaction setDisableActions:YES];
  _lead.path = p;
  [CATransaction commit];
  CGPathRelease(p);
}
- (void)obey:(NSString*)order {
  NSArray<NSString*>* a = [order componentsSeparatedByString:@" "];
  NSString* c = a[0];
  float x = a.count > 1 ? a[1].floatValue : 0, y = a.count > 2 ? a[2].floatValue : 0;
  auto is = [&](NSString* s) { return (bool)[c isEqualToString:s]; };
  [self awake];
  if (is(@"panel")) [self choose:(int)x];
  else if (is(@"go")) _live->tell([x](World& w) { w.go = (int)x; });
  else if (is(@"film"))
    _live->tell([x](World& w) {
      w.goFilm = x;
      w.plays = true;
    });
  else if (is(@"reel"))
    _live->tell([x](World& w) {
      w.reel = (int)x;
      w.goFilm = 0;
      w.plays = true;
    });
  else if (is(@"space")) [self space];
  else if (is(@"work"))
    _live->tell([x](World& w) {
      w.work = x;
      w.building = false;
    });
  else if (is(@"hour"))
    _live->tell([x](World& w) {
      w.hourTo = -1;
      w.lit = true;
      w.sky.hour = x;
    });
  else if (is(@"candles")) _live->tell([x](World& w) { w.sky.candles = x; });
  // a real click, in points from the lower left corner
  else if (is(@"slice"))
    _live->tell([x](World& w) {
      w.slice = w.forces = true;
      w.sliceX = x;
    });
  else if (is(@"forces"))
    _live->tell([x](World& w) {
      w.forces = x > 0;
      if (!w.forces) w.slice = false;
    });
  else if (is(@"take")) [self take];
  else if (is(@"fall"))
    _live->tell([x](World& w) {
      w.fall = x;
      w.falls = false;
    });
  else if (is(@"click")) _live->tell([x, y](World& w) { w.pick = v2(x, y); });
  else if (is(@"turn"))
    _live->tell([x, y](World& w) {
      w.leave();
      w.yawTo += x;
      w.pitchTo += y;
    });
  else if (is(@"hold")) {
    _live->held = (uint32_t)x;
    if (x) [self leave];
  } else if (is(@"walk")) _live->tell([x](World& w) { w.walks = x > 0; });
  else if (is(@"note")) {
    _sound.hall->key((int)x, y > 0);
    _keys.needsDisplay = YES;
  } else if (is(@"hide")) _hidden = x > 0;
  else if (is(@"picture")) _live->picture(a[1].UTF8String);
  else if (is(@"help")) [self help];
  else if (is(@"unplug")) [_sound unplug];
  else if (is(@"tap")) {
    [NSApp postEvent:[NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                        location:NSMakePoint(x, y)
                                   modifierFlags:0
                                       timestamp:0
                                    windowNumber:self.window.windowNumber
                                         context:nil
                                     eventNumber:0
                                      clickCount:1
                                        pressure:1]
             atStart:NO];
    [NSApp postEvent:[NSEvent mouseEventWithType:NSEventTypeLeftMouseUp
                                        location:NSMakePoint(x, y)
                                   modifierFlags:0
                                       timestamp:0
                                    windowNumber:self.window.windowNumber
                                         context:nil
                                     eventNumber:0
                                      clickCount:1
                                        pressure:0]
             atStart:NO];
  } else if (is(@"shot")) {
    // the picture and the controls on it; the glass is only tinted here, because the system does not hand out its blur
    std::vector<uint8_t> px;
    int w = 0, h = 0;
    if (_r.ready) _live->peek(px, w, h);
    else {
      w = (int)self.bounds.size.width * 2;
      h = (int)self.bounds.size.height * 2;
      px.assign((size_t)w * h * 4, 0);
    }
    if (!w) return;
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef c = CGBitmapContextCreate(px.data(), w, h, 8, w * 4, cs,
                                           (uint32_t)kCGImageAlphaNoneSkipFirst | (uint32_t)kCGBitmapByteOrder32Little);
    double k = w / self.bounds.size.width;
    CGContextScaleCTM(c, k, k);
    for (NSView* sub in self.subviews) {
      NSView* v = sub;
      if (v.hidden || v.alphaValue < .02) continue;
      NSRect f = v.frame;
      if ([v isKindOfClass:NSGlassEffectView.class]) {
        CGPathRef p =
            CGPathCreateWithRoundedRect(f, std::min(((NSGlassEffectView*)v).cornerRadius, f.size.height / 2),
                                        std::min(((NSGlassEffectView*)v).cornerRadius, f.size.height / 2), nil);
        CGContextSetRGBFillColor(c, .11, .11, .12, .80 * v.alphaValue);
        CGContextAddPath(c, p);
        CGContextFillPath(c);
        CGPathRelease(p);
        v = ((NSGlassEffectView*)v).contentView;
        f = [v convertRect:v.bounds toView:self];
      }
      NSBitmapImageRep* r = [v bitmapImageRepForCachingDisplayInRect:v.bounds];
      [v cacheDisplayInRect:v.bounds toBitmapImageRep:r];
      CGContextDrawImage(c, f, r.CGImage);
    }
    if (_lead.path) {
      CGContextAddPath(c, _lead.path);
      CGContextSetRGBStrokeColor(c, 1, 1, 1, .85);
      CGContextSetLineWidth(c, 1.25);
      CGContextStrokePath(c);
    }
    CGImageRef im = CGBitmapContextCreateImage(c);
    CGImageDestinationRef d =
        CGImageDestinationCreateWithURL((__bridge CFURLRef)[NSURL fileURLWithPath:a[1]], CFSTR("public.png"), 1, nil);
    CGImageDestinationAddImage(d, im, nil);
    CGImageDestinationFinalize(d);
    CFRelease(d);
    CGImageRelease(im);
    CGContextRelease(c);
    CGColorSpaceRelease(cs);
    fprintf(stderr, "shot %d x %d\n", w, h);
  } else if (is(@"roll")) {  // the next pictures, one after the other, in one file without a head: roll number path
    std::vector<std::vector<uint8_t>> px((size_t)x);
    int w = 0, h = 0;
    for (auto& p : px) _live->peek(p, w, h);
    FILE* f = fopen(a[2].UTF8String, "wb");
    if (f) {
      for (auto& p : px) fwrite(p.data(), 1, p.size(), f);
      fclose(f);
    }
    fprintf(stderr, "roll %d x %d\n", w, h);
  } else if (is(@"grain")) {
    // how restless is each of the next pictures: the mean difference of a point from its neighbours
    std::vector<uint8_t> p;
    int w = 0, h = 0;
    std::string line;
    for (int k = 0; k < (int)x; k++) {
      _live->peek(p, w, h);
      double s = 0;
      size_t n = 0;
      for (int j = 2; j < h - 2; j += 3)
        for (int i = 2; i < w - 2; i += 3) {
          auto g = [&](int a, int b) { return (int)p[((size_t)(j + b) * w + i + a) * 4 + 1]; };
          s += abs(4 * g(0, 0) - g(2, 0) - g(-2, 0) - g(0, 2) - g(0, -2)) / 4.0;
          n++;
        }
      char t[24];
      snprintf(t, sizeof t, "%.1f ", s / n);
      line += t;
    }
    fprintf(stderr, "grain %d: %s\n", _live->report().inner, line.c_str());
  } else if (is(@"inner")) _live->tell([x](World& w) { w.inner = (int)x; });
  else if (is(@"say")) {
    const World& w = _r.w;
    fprintf(stderr,
            "panel %d film %.2f work %.3f fall %.2f eye %.2f %.2f %.2f yaw %.2f pitch %.2f | gpu %.1f ms, %.1f "
            "pictures a second, inner height %d, echo %.2f s, song %.1f, tag %s / %s / %s | forces %d slice %d taken "
            "%d building %d plays %d music %d %.2f, bar %.1f%s\n",
            w.panel, w.film, w.work, w.fall, w.eye.x, w.eye.y, w.eye.z, w.yaw, w.pitch, _r.gpu, _r.fps, _r.inner,
            _r.echo, _sound.hall->songAt(), _r.tag.name.c_str(), _r.tag.what.c_str(), _r.tag.load.c_str(), w.forces,
            w.slice, w.taken, w.building, w.plays, (int)_sound.filmPlays, _sound.filmTime, _bar.alphaValue,
            _bar.hidden ? " away" : "");
  }
}
@end
