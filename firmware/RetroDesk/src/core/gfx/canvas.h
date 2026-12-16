// RetroDesk – 16-bit (RGB565) software canvas with clipping.
// Everything on screen is drawn through this class into a frame buffer in PSRAM;
// the display driver only receives finished rectangles.
#pragma once
#include <stdint.h>
#include "font.h"

static inline uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
static inline uint16_t hex565(uint32_t c) { return rgb(c >> 16, c >> 8, c); }
uint16_t blend565(uint16_t bg, uint16_t fg, uint8_t a /*0..255*/);

struct Rect {
  int16_t x = 0, y = 0, w = 0, h = 0;
  Rect() {}
  Rect(int x_, int y_, int w_, int h_) : x(x_), y(y_), w(w_), h(h_) {}
  bool empty() const { return w <= 0 || h <= 0; }
  int right() const { return x + w; }
  int bottom() const { return y + h; }
  bool contains(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
  Rect intersect(const Rect &o) const;
  Rect unite(const Rect &o) const;   // bounding box of both
  Rect inset(int d) const { return Rect(x + d, y + d, w - 2 * d, h - 2 * d); }
  bool overlaps(const Rect &o) const { return !intersect(o).empty(); }
};

enum Align : uint8_t { ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT };

// Pixel-art icon: rows of characters, each character is an index into a palette ('.' = transparent).
struct Icon {
  uint8_t w, h;
  const char *rows;          // w*h characters
  const uint32_t *palette;   // colors for '0'..'9','a'..'z' (index = char - '0' / char - 'a' + 10)
};

class Canvas {
 public:
  // buf holds a w x h area whose top-left pixel is at screen position (bufX, bufY).
  // With a full frame buffer bufX = bufY = 0; when rendering in strips the canvas covers one strip.
  Canvas(uint16_t *buf, int w, int h, int stride, int bufX = 0, int bufY = 0)
      : buf_(buf), bw_(w), bh_(h), stride_(stride), bx_(bufX), by_(bufY) { resetClip(); }

  // Coordinates passed to drawing calls are relative to the origin; the clip rect is absolute.
  void setOrigin(int x, int y) { ox_ = x; oy_ = y; }
  void setClip(const Rect &r);          // absolute coordinates, intersected with the buffer
  void resetClip() { clip_ = Rect(bx_, by_, bw_, bh_); ox_ = oy_ = 0; }
  Rect area() const { return Rect(bx_, by_, bw_, bh_); }   // screen area covered by the buffer
  const Rect &clip() const { return clip_; }
  int originX() const { return ox_; }
  int originY() const { return oy_; }
  int width() const { return bw_; }
  int height() const { return bh_; }
  uint16_t *buffer() { return buf_; }
  int stride() const { return stride_; }

  void pixel(int x, int y, uint16_t c);
  uint16_t getPixel(int x, int y) const;
  void fillRect(int x, int y, int w, int h, uint16_t c);
  void fillRect(const Rect &r, uint16_t c) { fillRect(r.x, r.y, r.w, r.h, c); }
  void blendRect(int x, int y, int w, int h, uint16_t c, uint8_t alpha);
  void hline(int x, int y, int w, uint16_t c) { fillRect(x, y, w, 1, c); }
  void vline(int x, int y, int h, uint16_t c) { fillRect(x, y, 1, h, c); }
  void rect(int x, int y, int w, int h, uint16_t c);
  void rect(const Rect &r, uint16_t c) { rect(r.x, r.y, r.w, r.h, c); }
  void line(int x0, int y0, int x1, int y1, uint16_t c);
  void thickLine(int x0, int y0, int x1, int y1, int t, uint16_t c);
  void circle(int cx, int cy, int r, uint16_t c);
  void fillCircle(int cx, int cy, int r, uint16_t c);
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c);
  void roundRect(int x, int y, int w, int h, int r, uint16_t c);
  void gradientV(int x, int y, int w, int h, uint16_t top, uint16_t bottom);
  void gradientH(int x, int y, int w, int h, uint16_t left, uint16_t right);
  void dither(int x, int y, int w, int h, uint16_t a, uint16_t b);   // checkerboard pattern
  void blit(int x, int y, int w, int h, const uint16_t *src, int srcStride);
  void icon(int x, int y, const Icon &ic, int scale = 1, bool disabled = false);

  // Text. Returns the advance in pixels. Handles UTF-8 and '\n' is not interpreted.
  int text(int x, int y, const char *s, const Font &f, uint16_t c);
  int textAligned(const Rect &r, const char *s, const Font &f, uint16_t c, Align a = ALIGN_CENTER);   // vertically centered
  static int textWidth(const char *s, const Font &f);
  // Word-wrapped text inside a box; returns used height.
  int textWrap(const Rect &r, const char *s, const Font &f, uint16_t c, int lineGap = 2);

 private:
  bool clipRect(int &x, int &y, int &w, int &h) const;   // translate + clip, false if nothing left
  uint16_t *at(int x, int y) const { return buf_ + (y - by_) * stride_ + (x - bx_); }   // absolute coordinates
  uint16_t *buf_;
  int bw_, bh_, stride_;
  int bx_ = 0, by_ = 0;
  Rect clip_;
  int ox_ = 0, oy_ = 0;
};
