// RetroDesk – the "hi-fi deck" look shared by Music and Internet Radio: a green LCD panel,
// LED level meters, scrolling text and transport button glyphs.
#pragma once
#include "../../core/window/app.h"
#include <stdio.h>
#include <string.h>

namespace deck {
inline uint16_t lcdBg() { return hex565(0x0A1610); }
inline uint16_t lcdOn() { return hex565(0x63F59A); }
inline uint16_t lcdMid() { return hex565(0x3BA866); }
inline uint16_t lcdDim() { return hex565(0x1D3F2B); }

inline void lcd(Canvas &c, const Rect &r) {
  if (theme::cur.flat) c.fillRoundRect(r.x, r.y, r.w, r.h, 8, lcdBg());
  else {
    c.fillRect(r, lcdBg());
    ui::bevel(c, r, false);
  }
}

// Two LED bars (left, right), 0..100
inline void vu(Canvas &c, const Rect &r, int l, int rr) {
  const int N = 16;
  int segW = (r.w - (N - 1) * 2) / N, bh = (r.h - 3) / 2;
  for (int ch = 0; ch < 2; ch++) {
    int v = ch ? rr : l, lit = (v * N + 50) / 100;
    for (int i = 0; i < N; i++) {
      uint16_t on = i < N * 6 / 10 ? hex565(0x3CE070) : i < N * 85 / 100 ? hex565(0xF0D040) : hex565(0xF04848);
      uint16_t off = i < N * 6 / 10 ? hex565(0x143820) : i < N * 85 / 100 ? hex565(0x3A3410) : hex565(0x3A1414);
      c.fillRect(r.x + i * (segW + 2), r.y + ch * (bh + 3), segW, bh, i < lit ? on : off);
    }
  }
}

// Text that scrolls sideways when it does not fit (call again every ~100 ms)
inline void marquee(Canvas &c, const Rect &r, const char *s, const Font &f, uint16_t col, uint32_t now) {
  int tw = Canvas::textWidth(s, f);
  Rect old = c.clip();
  c.setClip(old.intersect(Rect(c.originX() + r.x, c.originY() + r.y, r.w, r.h)));
  if (tw <= r.w) c.textAligned(Rect(r.x, r.y, r.w, r.h), s, f, col, ALIGN_LEFT);
  else {
    int gap = 48, period = tw + gap;
    int off = (int)((now / 35) % (uint32_t)period);
    c.textAligned(Rect(r.x - off, r.y, tw + 4, r.h), s, f, col, ALIGN_LEFT);
    c.textAligned(Rect(r.x - off + period, r.y, tw + 4, r.h), s, f, col, ALIGN_LEFT);
  }
  c.setClip(old);
}

enum Glyph : uint8_t { G_PLAY, G_PAUSE, G_STOP, G_PREV, G_NEXT, G_SHUFFLE, G_REPEAT, G_REPEAT1, G_STAR, G_STAR_EMPTY, G_SPEAKER };

inline void triRight(Canvas &c, int x, int cy, int w, int h, uint16_t col) {
  for (int i = 0; i < w; i++) {
    int hh = h * (w - i) / w;
    c.vline(x + i, cy - hh / 2, hh, col);
  }
}
inline void triLeft(Canvas &c, int x, int cy, int w, int h, uint16_t col) {
  for (int i = 0; i < w; i++) {
    int hh = h * (i + 1) / w;
    c.vline(x + i, cy - hh / 2, hh, col);
  }
}

inline void glyph(Canvas &c, int cx, int cy, Glyph g, uint16_t col) {
  switch (g) {
    case G_PLAY: triRight(c, cx - 6, cy, 14, 18, col); break;
    case G_PAUSE: c.fillRect(cx - 7, cy - 8, 5, 17, col), c.fillRect(cx + 2, cy - 8, 5, 17, col); break;
    case G_STOP: c.fillRect(cx - 7, cy - 7, 15, 15, col); break;
    case G_PREV:
      c.fillRect(cx - 9, cy - 7, 3, 15, col);
      triLeft(c, cx - 6, cy, 8, 15, col);
      triLeft(c, cx + 2, cy, 8, 15, col);
      break;
    case G_NEXT:
      triRight(c, cx - 9, cy, 8, 15, col);
      triRight(c, cx - 1, cy, 8, 15, col);
      c.fillRect(cx + 7, cy - 7, 3, 15, col);
      break;
    case G_SHUFFLE:
      c.thickLine(cx - 10, cy - 5, cx + 4, cy + 5, 2, col);
      c.thickLine(cx - 10, cy + 5, cx + 4, cy - 5, 2, col);
      triRight(c, cx + 4, cy - 5, 6, 9, col);
      triRight(c, cx + 4, cy + 5, 6, 9, col);
      break;
    case G_REPEAT:
    case G_REPEAT1:
      c.rect(cx - 10, cy - 6, 20, 13, col);
      c.rect(cx - 9, cy - 5, 18, 11, col);
      c.fillRect(cx - 3, cy + 4, 6, 5, theme::cur.face);
      triLeft(c, cx - 4, cy + 6, 5, 8, col);
      if (g == G_REPEAT1) c.textAligned(Rect(cx - 6, cy - 6, 12, 11), "1", font_ui, col);
      break;
    case G_STAR:
    case G_STAR_EMPTY: {
      // five-pointed star from two triangles and a body
      static const int8_t P[10][2] = {{0, -10}, {3, -3}, {10, -3}, {4, 2}, {6, 10}, {0, 5}, {-6, 10}, {-4, 2}, {-10, -3}, {-3, -3}};
      for (int i = 0; i < 10; i++) {
        int j = (i + 1) % 10;
        c.thickLine(cx + P[i][0], cy + P[i][1], cx + P[j][0], cy + P[j][1], 2, col);
      }
      if (g == G_STAR) {   // fill: scanlines through the outline polygon
        for (int y = -10; y <= 10; y++) {
          int xs[10], n = 0;
          for (int i = 0; i < 10; i++) {
            int j = (i + 1) % 10, y0 = P[i][1], y1 = P[j][1];
            if ((y0 <= y && y1 > y) || (y1 <= y && y0 > y)) xs[n++] = P[i][0] + (y - y0) * (P[j][0] - P[i][0]) / (y1 - y0);
          }
          for (int a = 0; a < n; a++)
            for (int b = a + 1; b < n; b++)
              if (xs[b] < xs[a]) {
                int t = xs[a];
                xs[a] = xs[b];
                xs[b] = t;
              }
          for (int k = 0; k + 1 < n; k += 2) c.hline(cx + xs[k], cy + y, xs[k + 1] - xs[k] + 1, col);
        }
      }
      break;
    }
    case G_SPEAKER:
      c.fillRect(cx - 8, cy - 3, 5, 7, col);
      triLeft(c, cx - 4, cy, 7, 15, col);
      break;
  }
}

// A button with a glyph (pressed = sunken)
inline void glyphButton(Canvas &c, const Rect &r, Glyph g, bool pressed, bool on = false, bool enabled = true) {
  ui::button(c, r, "", pressed || on, enabled);
  int d = pressed && !theme::cur.flat ? 1 : 0;
  glyph(c, r.x + r.w / 2 + d, r.y + r.h / 2 + d, g, enabled ? (on ? theme::cur.accent : theme::cur.text) : theme::cur.textDim);
}

// Seek / volume bar: groove + fill + knob
inline void bar(Canvas &c, const Rect &r, int permille, bool enabled = true) {
  int cy = r.y + r.h / 2;
  Rect g(r.x + 6, cy - 3, r.w - 12, 6);
  if (theme::cur.flat) c.fillRoundRect(g.x, g.y, g.w, g.h, 3, theme::cur.shadow);
  else {
    c.fillRect(g, theme::cur.field);
    ui::bevel(c, g, false, false);
  }
  int x = g.x + (int)((long)g.w * permille / 1000);
  if (enabled && permille > 0) c.fillRect(g.x + 1, g.y + 1, x - g.x - 1, g.h - 2, theme::cur.accent);
  if (!enabled) return;
  Rect k(x - 6, r.y + 2, 12, r.h - 4);
  if (theme::cur.flat) c.fillRoundRect(k.x, k.y, k.w, k.h, 4, theme::cur.light);
  else ui::panel(c, k);
}
inline int barValue(const Rect &r, int x) {   // 0..1000
  int v = (x - r.x - 6) * 1000 / (r.w - 12);
  return v < 0 ? 0 : v > 1000 ? 1000 : v;
}

inline void timeText(char *out, int n, uint32_t ms) {
  uint32_t s = ms / 1000;
  if (s >= 3600) snprintf(out, n, "%u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
  else snprintf(out, n, "%u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
}
}  // namespace deck
