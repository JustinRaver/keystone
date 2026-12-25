// The interface: the picture with hands on it, five panels in glass, and the label of a stone.
#pragma once
#import <AppKit/AppKit.h>
#include "live.h"

@interface Sight : NSView  // the picture; drag, keys and wheel move the camera
- (instancetype)initWithLive:(Live*)live layer:(CAMetalLayer*)layer sound:(Speaker*)sound;
- (void)obey:(NSString*)order;  // one order in words, for tests from the command line
@end
