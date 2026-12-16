// RetroDesk – software canvas implementation
#include "canvas.h"
#include <string.h>
#include <stdlib.h>

static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }

uint16_t blend565(uint16_t bg, uint16_t fg, uint8_t a) {
  if (a >= 250) return fg;
  if (a <= 5) return bg;
  // Blend each channel separately (5-6-5 bits)
  uint32_t rb = bg & 0xF81F, g = bg & 0x07E0;
  uint32_t frb = fg & 0xF81F, fgg = fg & 0x07E0;
  uint32_t al = (a + 4) >> 3;   // 0..32
  rb = (rb + (((frb - rb) * al) >> 5)) & 0xF81F;
  g = (g + (((fgg - g) * al) >> 5)) & 0x07E0;
  return rb | g;
}

Rect Rect::intersect(const Rect &o) const {
  int x0 = imax(x, o.x), y0 = imax(y, o.y);
  int x1 = imin(right(), o.right()), y1 = imin(bottom(), o.bottom());
  if (x1 <= x0 || y1 <= y0) return Rect();
  return Rect(x0, y0, x1 - x0, y1 - y0);
}

Rect Rect::unite(const Rect &o) const {
  if (empty()) return o;
  if (o.empty()) return *this;
  int x0 = imin(x, o.x), y0 = imin(y, o.y);
  int x1 = imax(right(), o.right()), y1 = imax(bottom(), o.bottom());
  return Rect(x0, y0, x1 - x0, y1 - y0);
}

void Canvas::setClip(const Rect &r) { clip_ = r.intersect(Rect(bx_, by_, bw_, bh_)); }

bool Canvas::clipRect(int &x, int &y, int &w, int &h) const {
  x += ox_;
  y += oy_;
  int x1 = imin(x + w, clip_.right()), y1 = imin(y + h, clip_.bottom());
  x = imax(x, clip_.x);
  y = imax(y, clip_.y);
  w = x1 - x;
  h = y1 - y;
  return w > 0 && h > 0;
}

void Canvas::pixel(int x, int y, uint16_t c) {
  x += ox_;
  y += oy_;
  if (clip_.contains(x, y)) *at(x, y) = c;
}

uint16_t Canvas::getPixel(int x, int y) const {
  x += ox_;
  y += oy_;
  if (!Rect(bx_, by_, bw_, bh_).contains(x, y)) return 0;
  return *at(x, y);
}

void Canvas::fillRect(int x, int y, int w, int h, uint16_t c) {
  if (!clipRect(x, y, w, h)) return;
  uint16_t *p = at(x, y);
  for (int j = 0; j < h; j++, p += stride_) {
    if (j == 0) {
      for (int i = 0; i < w; i++) p[i] = c;
    } else {
      memcpy(p, p - stride_, w * 2);   // copy the first row: faster than a loop
    }
  }
}

void Canvas::blendRect(int x, int y, int w, int h, uint16_t c, uint8_t alpha) {
  if (!clipRect(x, y, w, h)) return;
  for (int j = 0; j < h; j++) {
    uint16_t *p = at(x, y + j);
    for (int i = 0; i < w; i++) p[i] = blend565(p[i], c, alpha);
  }
}

void Canvas::rect(int x, int y, int w, int h, uint16_t c) {
  if (w <= 0 || h <= 0) return;
  hline(x, y, w, c);
  hline(x, y + h - 1, w, c);
  vline(x, y, h, c);
  vline(x + w - 1, y, h, c);
}

void Canvas::line(int x0, int y0, int x1, int y1, uint16_t c) {
  if (y0 == y1) { if (x1 < x0) { int t = x0; x0 = x1; x1 = t; } hline(x0, y0, x1 - x0 + 1, c); return; }
  if (x0 == x1) { if (y1 < y0) { int t = y0; y0 = y1; y1 = t; } vline(x0, y0, y1 - y0 + 1, c); return; }
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    pixel(x0, y0, c);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

void Canvas::thickLine(int x0, int y0, int x1, int y1, int t, uint16_t c) {
  if (t <= 1) { line(x0, y0, x1, y1, c); return; }
  int r = t / 2;
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    fillCircle(x0, y0, r, c);
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

void Canvas::circle(int cx, int cy, int r, uint16_t c) {
  int x = r, y = 0, err = 1 - r;
  while (x >= y) {
    pixel(cx + x, cy + y, c); pixel(cx + y, cy + x, c); pixel(cx - y, cy + x, c); pixel(cx - x, cy + y, c);
    pixel(cx - x, cy - y, c); pixel(cx - y, cy - x, c); pixel(cx + y, cy - x, c); pixel(cx + x, cy - y, c);
    y++;
    if (err < 0) err += 2 * y + 1;
    else { x--; err += 2 * (y - x) + 1; }
  }
}

void Canvas::fillCircle(int cx, int cy, int r, uint16_t c) {
  if (r <= 0) { pixel(cx, cy, c); return; }
  for (int y = -r; y <= r; y++) {
    int w = 0;
    while ((w + 1) * (w + 1) + y * y <= r * r + r) w++;
    hline(cx - w, cy + y, 2 * w + 1, c);
  }
}

void Canvas::fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) {
  if (r <= 0) { fillRect(x, y, w, h, c); return; }
  if (r * 2 > h) r = h / 2;
  if (r * 2 > w) r = w / 2;
  fillRect(x, y + r, w, h - 2 * r, c);
  for (int j = 0; j < r; j++) {
    int dy = r - j;   // distance from the corner center
    int dx = 0;
    while ((dx + 1) * (dx + 1) + dy * dy <= r * r) dx++;
    int inset = r - dx;
    hline(x + inset, y + j, w - 2 * inset, c);
    hline(x + inset, y + h - 1 - j, w - 2 * inset, c);
  }
}

void Canvas::roundRect(int x, int y, int w, int h, int r, uint16_t c) {
  if (r <= 0) { rect(x, y, w, h, c); return; }
  hline(x + r, y, w - 2 * r, c);
  hline(x + r, y + h - 1, w - 2 * r, c);
  vline(x, y + r, h - 2 * r, c);
  vline(x + w - 1, y + r, h - 2 * r, c);
  int px = r, py = 0, err = 1 - r;
  while (px >= py) {   // four quarter circles
    pixel(x + r - px, y + r - py, c); pixel(x + r - py, y + r - px, c);
    pixel(x + w - 1 - r + px, y + r - py, c); pixel(x + w - 1 - r + py, y + r - px, c);
    pixel(x + r - px, y + h - 1 - r + py, c); pixel(x + r - py, y + h - 1 - r + px, c);
    pixel(x + w - 1 - r + px, y + h - 1 - r + py, c); pixel(x + w - 1 - r + py, y + h - 1 - r + px, c);
    py++;
    if (err < 0) err += 2 * py + 1;
    else { px--; err += 2 * (py - px) + 1; }
  }
}

void Canvas::gradientV(int x, int y, int w, int h, uint16_t top, uint16_t bottom) {
  for (int j = 0; j < h; j++) hline(x, y + j, w, blend565(top, bottom, h > 1 ? j * 255 / (h - 1) : 0));
}

void Canvas::gradientH(int x, int y, int w, int h, uint16_t left, uint16_t right) {
  for (int i = 0; i < w; i++) vline(x + i, y, h, blend565(left, right, w > 1 ? i * 255 / (w - 1) : 0));
}

void Canvas::dither(int x, int y, int w, int h, uint16_t a, uint16_t b) {
  int cx = x, cy = y, cw = w, ch = h;
  if (!clipRect(cx, cy, cw, ch)) return;
  for (int j = 0; j < ch; j++) {
    uint16_t *p = at(cx, cy + j);
    for (int i = 0; i < cw; i++) p[i] = ((cx + i + cy + j) & 1) ? b : a;
  }
}

void Canvas::blit(int x, int y, int w, int h, const uint16_t *src, int srcStride) {
  int cx = x, cy = y, cw = w, ch = h;
  if (!clipRect(cx, cy, cw, ch)) return;
  int sx = cx - (x + ox_), sy = cy - (y + oy_);
  for (int j = 0; j < ch; j++) memcpy(at(cx, cy + j), src + (sy + j) * srcStride + sx, cw * 2);
}

void Canvas::icon(int x, int y, const Icon &ic, int scale, bool disabled) {
  for (int j = 0; j < ic.h; j++)
    for (int i = 0; i < ic.w; i++) {
      char ch = ic.rows[j * ic.w + i];
      if (ch == '.' || ch == ' ') continue;
      int idx = (ch >= 'a') ? ch - 'a' + 10 : ch - '0';
      uint16_t c = hex565(ic.palette[idx]);
      if (disabled) {   // grey out: average luminance
        uint8_t r = (c >> 11) << 3, g = ((c >> 5) & 63) << 2, b = (c & 31) << 3;
        uint8_t l = (r * 3 + g * 6 + b) / 10;
        l = 96 + l / 3;
        c = rgb(l, l, l);
      }
      if (scale == 1) pixel(x + i, y + j, c);
      else fillRect(x + i * scale, y + j * scale, scale, scale, c);
    }
}

int Canvas::text(int x, int y, const char *s, const Font &f, uint16_t c) {
  int pen = x;
  uint32_t cp;
  while ((cp = utf8_next(s))) {
    const Glyph *g = font_find(f, cp);
    if (!g) g = font_find(f, '?');
    if (!g) continue;
    if (g->w && g->h) {
      // Quick reject when the glyph is completely outside the clip
      int gx = pen + g->xo + ox_, gy = y + g->yo + oy_;
      if (gx < clip_.right() && gy < clip_.bottom() && gx + g->w > clip_.x && gy + g->h > clip_.y) {
        const uint8_t *bits = f.bits + g->off;
        int n = 0;
        for (int j = 0; j < g->h; j++)
          for (int i = 0; i < g->w; i++, n++) {
            uint8_t a = (n & 1) ? (bits[n >> 1] & 0x0F) : (bits[n >> 1] >> 4);
            if (!a) continue;
            int px = gx + i, py = gy + j;
            if (!clip_.contains(px, py)) continue;
            uint16_t *p = at(px, py);
            *p = (a == 15) ? c : blend565(*p, c, a * 17);
          }
      }
    }
    pen += g->adv;
  }
  return pen - x;
}

int Canvas::textWidth(const char *s, const Font &f) {
  int w = 0;
  uint32_t cp;
  while ((cp = utf8_next(s))) {
    const Glyph *g = font_find(f, cp);
    if (!g) g = font_find(f, '?');
    if (g) w += g->adv;
  }
  return w;
}

int Canvas::textAligned(const Rect &r, const char *s, const Font &f, uint16_t c, Align a) {
  int w = textWidth(s, f);
  int x = a == ALIGN_LEFT ? r.x : a == ALIGN_RIGHT ? r.right() - w : r.x + (r.w - w) / 2;
  int y = r.y + (r.h - f.lineH) / 2;
  return text(x, y, s, f, c);
}

int Canvas::textWrap(const Rect &r, const char *s, const Font &f, uint16_t c, int lineGap) {
  char line[160];
  int y = r.y;
  const char *p = s;
  while (*p) {
    // Take as many words as fit into the width
    int len = 0, lastSpace = -1;
    const char *q = p;
    while (*q && *q != '\n' && len < (int)sizeof(line) - 1) {
      line[len] = *q;
      line[len + 1] = 0;
      if (*q == ' ') lastSpace = len;
      if (textWidth(line, f) > r.w && lastSpace > 0) {
        len = lastSpace;
        q = p + lastSpace + 1;
        break;
      }
      len++;
      q++;
    }
    line[len] = 0;
    text(r.x, y, line, f, c);
    y += f.lineH + lineGap;
    if (*q == '\n') q++;
    p = q;
    if (y > r.bottom()) break;
  }
  return y - r.y;
}
