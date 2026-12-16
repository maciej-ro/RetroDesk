// RetroDesk – big clock digits and blocky text that can be drawn rotated by 90° steps.
// Used by full screen views (FlipTimer, alarm clock) where the board may stand on any edge.
#pragma once
#include "../gfx/canvas.h"

namespace big {

// Draws in a "logical" square of size S that is rotated by rot * 90° clockwise on the screen.
struct Rot {
  Canvas &c;
  int S, rot;
  Rot(Canvas &cv, int size, int r) : c(cv), S(size), rot(r & 3) {}
  void map(int lx, int ly, int &px, int &py) const {
    switch (rot) {
      case 1: px = S - 1 - ly, py = lx; break;
      case 2: px = S - 1 - lx, py = S - 1 - ly; break;
      case 3: px = ly, py = S - 1 - lx; break;
      default: px = lx, py = ly;
    }
  }
  void fillRect(int x, int y, int w, int h, uint16_t col) const {
    if (w <= 0 || h <= 0) return;
    int ax, ay, bx, by;
    map(x, y, ax, ay);
    map(x + w - 1, y + h - 1, bx, by);
    int x0 = ax < bx ? ax : bx, y0 = ay < by ? ay : by;
    c.fillRect(x0, y0, (ax > bx ? ax - bx : bx - ax) + 1, (ay > by ? ay - by : by - ay) + 1, col);
  }
  void fillCircle(int x, int y, int r, uint16_t col) const {
    int px, py;
    map(x, y, px, py);
    c.fillCircle(px, py, r, col);
  }
};

// 7-segment style digits ("0".."9", ':' and ' '). h = digit height; returns the width used.
int digitsWidth(const char *s, int h);
int digits(const Rot &r, int x, int y, const char *s, int h, uint16_t col, uint16_t dimCol);

// Blocky 5x7 capitals, digits and a few signs, each dot `scale` pixels. Returns the width used.
int textWidth(const char *s, int scale);
int text(const Rot &r, int x, int y, const char *s, int scale, uint16_t col);

}  // namespace big
