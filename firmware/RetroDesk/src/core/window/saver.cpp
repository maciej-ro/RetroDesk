// RetroDesk – screen savers
#include "saver.h"
#include "../ui/icons.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace saver {

static int kind = STARFIELD, W = 480, H = 480;
static uint32_t last = 0;

const char *name(int k) {
  static const char *N[] = {"Starfield", "Matrix", "Spinning logo"};
  return k >= 0 && k < COUNT ? N[k] : "";
}

// ---- Starfield -------------------------------------------------------------------------------
static const int NS = 160;
struct Star {
  float x, y, z;
};
static Star stars[NS];
static void resetStar(Star &s, bool far) {
  s.x = (rand() % 2000 - 1000) / 1000.0f;
  s.y = (rand() % 2000 - 1000) / 1000.0f;
  s.z = far ? 1.0f : (rand() % 1000) / 1000.0f + 0.05f;
}

// ---- Matrix ----------------------------------------------------------------------------------
static const int MCOLS = 40, MROWS = 30;
static int cols = 0, rows = 0;
static float head[MCOLS], speed[MCOLS];
static uint8_t len_[MCOLS];
static char glyph[MCOLS][MROWS];
static const char *GLYPHS = "0123456789ABCDEFGHJKLMNPQRSTUVWXYZ$#@%&*+=<>";
static char rndGlyph() { return GLYPHS[rand() % strlen(GLYPHS)]; }

// ---- Logo ------------------------------------------------------------------------------------
static float lx, ly, vx, vy, ang;

void start(int k, int w, int h) {
  kind = k;
  W = w;
  H = h;
  last = 0;
  for (Star &s : stars) resetStar(s, false);
  cols = W / 18 < MCOLS ? W / 18 : MCOLS;
  rows = H / 22 + 1 < MROWS ? H / 22 + 1 : MROWS;
  for (int c = 0; c < cols; c++) {
    head[c] = -(rand() % (rows * 2));
    speed[c] = 6 + rand() % 14;
    len_[c] = 6 + rand() % 14;
    for (int r = 0; r < rows; r++) glyph[c][r] = rndGlyph();
  }
  lx = W / 3;
  ly = H / 4;
  vx = 70;
  vy = 52;
  ang = 0;
}

void step(uint32_t now) {
  float dt = last ? (now - last) / 1000.0f : 0.03f;
  if (dt > 0.2f) dt = 0.2f;
  last = now;
  if (kind == STARFIELD) {
    for (Star &s : stars) {
      s.z -= dt * 0.35f;
      if (s.z <= 0.02f) resetStar(s, true);
    }
  } else if (kind == MATRIX) {
    for (int c = 0; c < cols; c++) {
      head[c] += speed[c] * dt;
      if (head[c] - len_[c] > rows) {
        head[c] = -(rand() % rows);
        speed[c] = 6 + rand() % 14;
      }
      if (rand() % 4 == 0) glyph[c][rand() % rows] = rndGlyph();
    }
  } else {
    lx += vx * dt;
    ly += vy * dt;
    int size = 12 * 10;
    if (lx < 0) { lx = 0; vx = -vx; }
    if (ly < 0) { ly = 0; vy = -vy; }
    if (lx > W - size) { lx = W - size; vx = -vx; }
    if (ly > H - size - 40) { ly = H - size - 40; vy = -vy; }
    ang += dt * 2.0f;
  }
}

void draw(Canvas &c) {
  Rect clip = c.clip();
  c.fillRect(clip, 0x0000);
  if (kind == STARFIELD) {
    for (const Star &s : stars) {
      int sx = W / 2 + (int)(s.x / s.z * W * 0.5f), sy = H / 2 + (int)(s.y / s.z * H * 0.5f);
      int sz = s.z < 0.25f ? 3 : s.z < 0.55f ? 2 : 1;
      uint8_t b = (uint8_t)(255 * (1.0f - s.z * 0.8f));
      if (sx >= 0 && sy >= 0 && sx < W && sy < H) c.fillRect(sx, sy, sz, sz, rgb(b, b, b));
    }
  } else if (kind == MATRIX) {
    for (int col = 0; col < cols; col++) {
      int x = col * 18 + 2;
      if (x + 18 < clip.x || x > clip.right()) continue;
      int h = (int)head[col];
      for (int r = h - len_[col]; r <= h; r++) {
        if (r < 0 || r >= rows) continue;
        int y = r * 22;
        if (y + 22 < clip.y || y > clip.bottom()) continue;
        uint16_t color;
        if (r == h) color = rgb(220, 255, 220);
        else {
          int fade = 255 - (h - r) * 230 / len_[col];
          color = rgb(0, fade < 40 ? 40 : fade, 0);
        }
        char s[2] = {glyph[col][r], 0};
        c.text(x, y, s, font_mono, color);
      }
    }
  } else {
    // Spinning logo: the icon is squeezed horizontally with cos(angle), flipped when negative
    const int S = 10;
    float k = cosf(ang);
    int w = (int)(12 * S * fabsf(k));
    if (w < 2) w = 2;
    int x0 = (int)lx + (12 * S - w) / 2, y0 = (int)ly;
    for (int ix = 0; ix < w; ix++) {
      int src = ix * 12 / w;
      if (k < 0) src = 11 - src;
      for (int iy = 0; iy < 12; iy++) {
        char ch = ICON_LOGO.rows[iy * 12 + src];
        if (ch == '.') continue;
        int idx = ch >= 'a' ? ch - 'a' + 10 : ch - '0';
        uint16_t col = hex565(ICON_LOGO.palette[idx]);
        if (k < 0) col = blend565(col, 0, 90);   // the back side is darker
        c.fillRect(x0 + ix, y0 + iy * S, 1, S, col);
      }
    }
    c.textAligned(Rect(0, (int)ly + 12 * S + 6, W, 30), "", font_ui, 0xFFFF);
    c.text(x0 + w / 2 - Canvas::textWidth("RetroDesk", font_ui_b) / 2, y0 + 12 * S + 6, "RetroDesk", font_ui_b, rgb(120, 140, 200));
  }
}

}  // namespace saver
