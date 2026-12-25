// Keystone, the app.
#include "panel.h"
#import <MetalFX/MetalFX.h>

@interface App : NSObject <NSApplicationDelegate, NSWindowDelegate>
@end
@implementation App {
  NSWindow* _window;
  Sight* _sight;
  Speaker* _sound;
  std::unique_ptr<Live> _live;
  dispatch_source_t _orders;
}
- (void)menus {
  NSMenu* bar = [NSMenu new];
  auto add = [&](NSString* name) {
    NSMenuItem* i = [NSMenuItem new];
    [bar addItem:i];
    NSMenu* m = [[NSMenu alloc] initWithTitle:name];
    i.submenu = m;
    return m;
  };
  NSMenu* app = add(@"Keystone");
  [app addItemWithTitle:@"About Keystone" action:@selector(orderFrontStandardAboutPanel:) keyEquivalent:@""];
  [app addItem:NSMenuItem.separatorItem];
  [app addItemWithTitle:@"Hide Keystone" action:@selector(hide:) keyEquivalent:@"h"];
  [app addItem:NSMenuItem.separatorItem];
  [app addItemWithTitle:@"Quit Keystone" action:@selector(terminate:) keyEquivalent:@"q"];
  NSMenu* view = add(@"View");
  NSMenuItem* full = [view addItemWithTitle:@"Enter Full Screen"
                                     action:@selector(toggleFullScreen:)
                              keyEquivalent:@"f"];
  full.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagControl;
  NSMenu* win = add(@"Window");
  [win addItemWithTitle:@"Minimize" action:@selector(performMiniaturize:) keyEquivalent:@"m"];
  [win addItemWithTitle:@"Close" action:@selector(performClose:) keyEquivalent:@"w"];
  NSApp.mainMenu = bar;
  NSApp.windowsMenu = win;
}
- (void)applicationDidFinishLaunching:(NSNotification*)n {
  [self menus];
  id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
  if (![dev supportsFamily:MTLGPUFamilyApple9] || ![MTLFXTemporalDenoisedScalerDescriptor supportsDevice:dev]) {
    NSAlert* a = [NSAlert new];
    a.messageText = @"Keystone cannot run on this Mac";
    a.informativeText = @"It needs an Apple chip with ray tracing in hardware: M3 or newer.";
    [a runModal];
    [NSApp terminate:nil];
    return;
  }
  if (const double gb = NSProcessInfo.processInfo.physicalMemory / 1073741824.; gb < 15.5) {
    NSAlert* a = [NSAlert new];
    a.messageText = @"Keystone needs 16 GB of memory";
    a.informativeText =
        [NSString stringWithFormat:@"This Mac has %.0f GB. The church may start very slowly here, or not at all.", gb];
    [a addButtonWithTitle:@"Quit"];
    [a addButtonWithTitle:@"Open Anyway"];
    if ([a runModal] == NSAlertFirstButtonReturn) {
      [NSApp terminate:nil];
      return;
    }
  }
  CAMetalLayer* l = [CAMetalLayer layer];
  l.device = dev;
  l.pixelFormat = MTLPixelFormatBGRA8Unorm;
  l.framebufferOnly = NO;
  l.maximumDrawableCount = 3;
  l.opaque = YES;
  CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  l.colorspace = cs;
  CGColorSpaceRelease(cs);
  l.contentsGravity = kCAGravityResizeAspectFill;
  _sound = [Speaker new];
  _live.reset(new Live(l, _sound, NSBundle.mainBundle.resourcePath));
  NSArray<NSString*>* args = NSProcessInfo.processInfo.arguments;
  NSUInteger at = [args indexOfObject:@"--window"];
  NSRect screen = NSScreen.mainScreen.visibleFrame;
  NSSize z = NSMakeSize(floor(screen.size.width * .86), 0);
  z.height = floor(z.width * 9 / 16);
  if (at != NSNotFound && at + 2 < args.count) z = NSMakeSize(args[at + 1].doubleValue, args[at + 2].doubleValue);
  else if (z.height > screen.size.height * .92) {
    z.height = floor(screen.size.height * .92);
    z.width = floor(z.height * 16 / 9);
  }
  _window = [[NSWindow alloc]
      initWithContentRect:NSMakeRect(0, 0, z.width, z.height)
                styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable |
                          NSWindowStyleMaskResizable | NSWindowStyleMaskFullSizeContentView
                  backing:NSBackingStoreBuffered
                    defer:NO];
  _window.title = @"Keystone";
  _window.titlebarAppearsTransparent = YES;
  _window.titleVisibility = NSWindowTitleHidden;
  _window.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
  _window.backgroundColor = NSColor.blackColor;
  _window.minSize = NSMakeSize(820, 520);
  _window.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
  _window.delegate = self;
  _window.releasedWhenClosed = NO;
  _sight = [[Sight alloc] initWithLive:_live.get() layer:l sound:_sound];
  _window.contentView = _sight;
  [_window center];
  const bool test = [args containsObject:@"--orders"];
  if (test) {
    _sound.mute = YES;
    [_window orderFrontRegardless];
  } else {
    [_window makeKeyAndOrderFront:nil];
    [NSApp activate];
  }
  [_window makeFirstResponder:_sight];
  _live->start();
  if (test) {  // silent, without the focus, with orders in words from the standard input
    fprintf(stderr, "window %ld\n", (long)_window.windowNumber);
    __weak App* me = self;
    Sight* s = _sight;
    static std::string line;
    _orders = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, 0, 0, dispatch_get_main_queue());
    dispatch_source_set_event_handler(_orders, ^{
      char b[512];
      ssize_t n = read(0, b, sizeof b);
      if (n <= 0) {
        App* a = me;
        if (a) dispatch_source_cancel(a->_orders);
        return;
      }
      line.append(b, n);
      size_t e;
      while ((e = line.find('\n')) != std::string::npos) {
        std::string one = line.substr(0, e);
        line.erase(0, e + 1);
        if (one == "quit") [NSApp terminate:nil];
        else if (one.size()) [s obey:@(one.c_str())];
      }
    });
    dispatch_resume(_orders);
  }
}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)a {
  return YES;
}
// after the last picture is saved. Not exit(): it would clear away what the background still uses to load the fall
- (void)applicationWillTerminate:(NSNotification*)n {
  if (_live) _live->stop();
  _exit(0);
}
@end
int main() {
  @autoreleasepool {
    static App* a = [App new];
    NSApplication* app = NSApplication.sharedApplication;
    app.activationPolicy = [NSProcessInfo.processInfo.arguments containsObject:@"--orders"]
                               ? NSApplicationActivationPolicyAccessory
                               : NSApplicationActivationPolicyRegular;
    app.delegate = a;
    [app run];
  }
}
