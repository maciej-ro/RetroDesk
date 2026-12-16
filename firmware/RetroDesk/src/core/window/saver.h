// RetroDesk – screen savers: Starfield, Matrix, Spinning logo
#pragma once
#include "../gfx/canvas.h"

namespace saver {
enum Kind : uint8_t { STARFIELD, MATRIX, LOGO, COUNT };
const char *name(int kind);
void start(int kind, int w, int h);
void step(uint32_t now);      // advance the animation
void draw(Canvas &c);         // draw everything inside the clip
}
