// The title, which stands in the sky of the picture, and the lines that are drawn over the picture in the app and in
// the film.
#pragma once
#include "film.h"
#import <CoreGraphics/CoreGraphics.h>
CGPoint drawTitle(CGContextRef c, double w, double h);  // y grows upwards; gives the left end of its lowest line
// gives the title to the renderer, once for each size of the picture
void layTitle(Renderer& R);
// lift: how far a caption goes up to leave room for the controls
void drawCards(CGContextRef c, double w, double h, const Moment& m, double lift = 0);
