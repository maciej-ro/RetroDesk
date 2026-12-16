// RetroDesk – Paint: 196x150 picture with 16 colours, shown at 2x.
// Tools: pen, brush, line, rectangle, filled box, oval, fill, eraser; one level of undo;
// open/save 16-colour BMP files on the SD card. Left button = colour, right button = white.
// The picture uses 4 bits per pixel (15 KB), so it also fits on boards without PSRAM.
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/window/dialogs.h"
#include "../../core/system/fs.h"
#include "../../core/ui/icons.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vector>

using theme::cur;

static const int PW = 196, PH = 150, Z = 2;
static const uint32_t PALETTE[16] = {0x000000, 0x808080, 0x800000, 0x808000, 0x008000, 0x008080, 0x000080, 0x800080,
                                     0xFFFFFF, 0xC0C0C0, 0xFF0000, 0xFFFF00, 0x00FF00, 0x00FFFF, 0x0000FF, 0xFF00FF};

class PaintApp : public App {
  enum Tool { PEN, BRUSH, LINE, RECT, BOX, OVAL, FILL, ERASE, T_COUNT };
  enum { A_UNDO = T_COUNT, A_CLEAR, A_OPEN, A_SAVE, A_COUNT };
  uint8_t *img = nullptr, *undoImg = nullptr;   // 2 pixels per byte
  int tool = PEN, color = 0, down = -1;
  bool drawing = false, haveUndo = false;
  int sx = 0, sy = 0, lx = 0, ly = 0, ex = 0, ey = 0, useColor = 0;
  char path[160] = "";

  Rect btnR(int i) const { return Rect(4 + (i % 2) * 34, 4 + (i / 2) * 34, 32, 32); }
  Rect canvasR() const { return Rect(76, 4, PW * Z, PH * Z); }
  Rect swatch(int i) const { return Rect(76 + (i % 8) * 30, PH * Z + 10 + (i / 8) * 30, 26, 26); }
  Rect curColor() const { return Rect(76 + 8 * 30 + 10, PH * Z + 10, 56, 56); }

  int get(int x, int y) const {
    if (x < 0 || y < 0 || x >= PW || y >= PH) return -1;
    uint8_t b = img[(y * PW + x) >> 1];
    return (x & 1) ? (b & 15) : (b >> 4);
  }
  void set(int x, int y, int c) {
    if (x < 0 || y < 0 || x >= PW || y >= PH) return;
    uint8_t &b = img[(y * PW + x) >> 1];
    b = (x & 1) ? ((b & 0xF0) | c) : ((b & 0x0F) | (c << 4));
  }
  void dot(int x, int y, int c, int r) {
    for (int dy = -r; dy <= r; dy++)
      for (int dx = -r; dx <= r; dx++)
        if (dx * dx + dy * dy <= r * r + r) set(x + dx, y + dy, c);
  }
  void lineTo(int x0, int y0, int x1, int y1, int c, int r) {
    int dx = abs(x1 - x0), sx_ = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy_ = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
      dot(x0, y0, c, r);
      if (x0 == x1 && y0 == y1) break;
      int e2 = 2 * err;
      if (e2 >= dy) { err += dy; x0 += sx_; }
      if (e2 <= dx) { err += dx; y0 += sy_; }
    }
  }
  void shape(int t, int x0, int y0, int x1, int y1, int c) {
    if (t == LINE) lineTo(x0, y0, x1, y1, c, 0);
    else if (t == RECT || t == BOX) {
      int a = x0 < x1 ? x0 : x1, b = x0 < x1 ? x1 : x0, d = y0 < y1 ? y0 : y1, e = y0 < y1 ? y1 : y0;
      for (int y = d; y <= e; y++)
        for (int x = a; x <= b; x++)
          if (t == BOX || y == d || y == e || x == a || x == b) set(x, y, c);
    } else if (t == OVAL) {
      float cx = (x0 + x1) / 2.0f, cy = (y0 + y1) / 2.0f, rx = abs(x1 - x0) / 2.0f + 0.5f, ry = abs(y1 - y0) / 2.0f + 0.5f;
      for (int i = 0; i < 360; i++) {
        float a = i * 3.14159265f / 180;
        set((int)(cx + rx * cosf(a)), (int)(cy + ry * sinf(a)), c);
      }
    }
  }
  void flood(int x, int y, int c) {
    int target = get(x, y);
    if (target < 0 || target == c) return;
    std::vector<uint32_t> st;
    st.push_back((y << 16) | x);
    while (!st.empty()) {
      uint32_t v = st.back();
      st.pop_back();
      int px = v & 0xFFFF, py = v >> 16;
      int l = px;
      while (l > 0 && get(l - 1, py) == target) l--;
      for (int i = l; i < PW && get(i, py) == target; i++) {
        set(i, py, c);
        if (py > 0 && get(i, py - 1) == target) st.push_back(((py - 1) << 16) | i);
        if (py < PH - 1 && get(i, py + 1) == target) st.push_back(((py + 1) << 16) | i);
      }
    }
  }
  void snapshot() {
    memcpy(undoImg, img, PW * PH / 2);
    haveUndo = true;
  }
  void invalidatePic(int x0, int y0, int x1, int y1, int pad = 4) {
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    Rect c = canvasR();
    invalidate(Rect(c.x + (x0 - pad) * Z, c.y + (y0 - pad) * Z, (x1 - x0 + 2 * pad + 1) * Z, (y1 - y0 + 2 * pad + 1) * Z).intersect(c));
  }

  // 16-colour BMP
  bool saveBmp(const char *p) {
    FILE *f = fopen(p, "wb");
    if (!f) return false;
    int rowBytes = ((PW + 1) / 2 + 3) & ~3;
    uint32_t dataSize = rowBytes * PH, off = 14 + 40 + 64, fsz = off + dataSize;
    uint8_t h[54] = {'B', 'M'};
    memcpy(h + 2, &fsz, 4);
    memcpy(h + 10, &off, 4);
    uint32_t v = 40;
    memcpy(h + 14, &v, 4);
    int32_t w = PW, hh = PH;
    memcpy(h + 18, &w, 4);
    memcpy(h + 22, &hh, 4);
    h[26] = 1;
    h[28] = 4;
    memcpy(h + 34, &dataSize, 4);
    v = 16;
    memcpy(h + 46, &v, 4);
    fwrite(h, 1, 54, f);
    for (uint32_t c : PALETTE) {
      uint8_t q[4] = {(uint8_t)c, (uint8_t)(c >> 8), (uint8_t)(c >> 16), 0};
      fwrite(q, 1, 4, f);
    }
    uint8_t row[128] = {0};
    for (int y = PH - 1; y >= 0; y--) {
      memcpy(row, img + y * PW / 2, PW / 2);
      fwrite(row, 1, rowBytes, f);
    }
    fclose(f);
    snprintf(path, sizeof(path), "%s", p);
    setTitle(fsx::baseName(p));
    return true;
  }
  bool loadBmp(const char *p) {
    FILE *f = fopen(p, "rb");
    if (!f) return false;
    uint8_t h[54];
    bool ok = fread(h, 1, 54, f) == 54 && h[0] == 'B' && h[1] == 'M' && h[28] == 4;
    int32_t w = 0, hh = 0;
    uint32_t off = 0;
    memcpy(&w, h + 18, 4);
    memcpy(&hh, h + 22, 4);
    memcpy(&off, h + 10, 4);
    if (!ok || w <= 0 || w > PW || abs(hh) > PH) {
      fclose(f);
      return false;
    }
    snapshot();
    memset(img, 0x88, PW * PH / 2);   // white background
    int rowBytes = ((w + 1) / 2 + 3) & ~3;
    uint8_t row[128];
    for (int r = 0; r < abs(hh); r++) {
      fseek(f, off + r * rowBytes, SEEK_SET);
      if (fread(row, 1, rowBytes, f) != (size_t)rowBytes) break;
      int y = hh > 0 ? hh - 1 - r : r;
      for (int x = 0; x < w; x++) set(x, y, (x & 1) ? (row[x / 2] & 15) : (row[x / 2] >> 4));
    }
    fclose(f);
    snprintf(path, sizeof(path), "%s", p);
    setTitle(fsx::baseName(p));
    invalidate();
    return true;
  }

  void action(int a) {
    int wid = win->id;
    char dir[160];
    fsx::join(dir, sizeof(dir), fsx::root(), "Pictures");
    if (a < T_COUNT) {
      tool = a;
      invalidate(Rect(0, 0, 74, clientH()));
    } else if (a == A_UNDO && haveUndo) {
      uint8_t *t = img;
      img = undoImg;
      undoImg = t;
      invalidate(canvasR());
    } else if (a == A_CLEAR) {
      snapshot();
      memset(img, 0x88, PW * PH / 2);
      invalidate(canvasR());
    } else if (a == A_SAVE) {
      if (path[0]) saveBmp(path);
      else
        dialogs::saveFile("Save picture", dir, "picture", "bmp", [wid](const char *p) {
          Window *w = wm::findWindow(wid);
          if (w && !((PaintApp *)w->app)->saveBmp(p)) wm::message("Paint", "Could not save (is there an SD card?).");
        });
    } else if (a == A_OPEN)
      dialogs::openFile("Open picture", dir, "bmp", [wid](const char *p) {
        Window *w = wm::findWindow(wid);
        if (w && !((PaintApp *)w->app)->loadBmp(p)) wm::message("Paint", "Only 16-colour BMP pictures up to 196x150 can be opened.");
      });
  }

 public:
  ~PaintApp() {
    free(img);
    free(undoImg);
  }
  void onOpen() override {
    img = (uint8_t *)malloc(PW * PH / 2);
    undoImg = (uint8_t *)malloc(PW * PH / 2);
    if (img) memset(img, 0x88, PW * PH / 2);
    if (undoImg) memset(undoImg, 0x88, PW * PH / 2);
  }

  // Small pictures instead of labels: the buttons are only 32 px wide
  void drawToolGlyph(Canvas &c, int i, int x, int y, uint16_t k) {
    int cx = x + 16, cy = y + 16;
    switch (i) {
      case 0: c.line(x + 9, y + 23, x + 22, y + 9, k); c.line(x + 10, y + 23, x + 23, y + 10, k); c.pixel(x + 8, y + 24, k); break;   // pen
      case 1: c.fillCircle(cx - 2, cy + 3, 5, k); c.thickLine(cx + 1, cy, cx + 8, cy - 8, 2, k); break;                               // brush
      case 2: c.thickLine(x + 8, y + 23, x + 24, y + 9, 2, k); break;                                                                // line
      case 3: c.rect(x + 8, y + 10, 16, 12, k); c.rect(x + 9, y + 11, 14, 10, k); break;                                            // rectangle
      case 4: c.fillRect(x + 8, y + 10, 16, 12, k); break;                                                                          // filled box
      case 5: c.circle(cx, cy, 8, k); c.circle(cx, cy, 7, k); break;                                                                // oval
      case 6:                                                                                                                       // fill bucket
        c.rect(x + 9, y + 12, 12, 12, k);
        c.fillRect(x + 10, y + 17, 10, 6, k);
        c.line(x + 21, y + 12, x + 24, y + 18, k);
        c.fillCircle(x + 24, y + 21, 2, k);
        break;
      case 7: c.fillRect(x + 8, y + 12, 8, 9, k); c.rect(x + 8, y + 12, 17, 9, k); break;                                           // eraser
      case 8:   // undo: curved arrow
        c.circle(cx + 1, cy + 2, 7, k);
        c.fillRect(x + 8, y + 18, 18, 8, cur.face);
        c.fillRect(x + 6, y + 14, 6, 2, k);
        c.line(x + 6, y + 15, x + 9, y + 11, k);
        c.line(x + 6, y + 15, x + 10, y + 19, k);
        break;
      case 9: c.thickLine(x + 9, y + 9, x + 23, y + 23, 2, k); c.thickLine(x + 23, y + 9, x + 9, y + 23, 2, k); break;   // clear
      case 10: c.icon(x + 4, y + 4, ICON_FOLDER, 2, k == cur.textDim); break;                                          // open
      default:   // save: a floppy disk
        c.fillRoundRect(x + 8, y + 8, 17, 17, 2, k);
        c.fillRect(x + 11, y + 9, 10, 6, cur.face);
        c.fillRect(x + 18, y + 10, 2, 4, k);
        c.fillRect(x + 11, y + 18, 11, 6, 0xFFFF);
    }
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    static const char *L[A_COUNT] = {"Pen", "Brs", "Lin", "Rec", "Box", "Ovl", "Fil", "Ers", "Und", "Clr", "Opn", "Sav"};
    for (int i = 0; i < A_COUNT; i++) {
      bool on = i == tool || down == i;
      bool en = i != A_UNDO || haveUndo;
      Rect b = btnR(i);
      ui::button(c, b, "", on, en);
      drawToolGlyph(c, i, b.x + (on ? 1 : 0), b.y + (on ? 1 : 0), en ? cur.text : cur.textDim);
      (void)L;
    }
    Rect cr = canvasR();
    if (!img) {
      c.textAligned(cr, "Not enough memory", font_ui, cur.text);
      return;
    }
    // Only the picture pixels inside the clip
    Rect clip(c.clip().x - c.originX(), c.clip().y - c.originY(), c.clip().w, c.clip().h);
    Rect v = clip.intersect(cr);
    if (!v.empty()) {
      int x0 = (v.x - cr.x) / Z, x1 = (v.right() - cr.x + Z - 1) / Z, y0 = (v.y - cr.y) / Z, y1 = (v.bottom() - cr.y + Z - 1) / Z;
      static uint16_t pal565[16];
      for (int i = 0; i < 16; i++) pal565[i] = hex565(PALETTE[i]);
      for (int y = y0; y < y1 && y < PH; y++)
        for (int x = x0; x < x1 && x < PW; x++) c.fillRect(cr.x + x * Z, cr.y + y * Z, Z, Z, pal565[get(x, y)]);
      // Shape preview while dragging
      if (drawing && (tool == LINE || tool == RECT || tool == BOX || tool == OVAL)) {
        uint16_t col = hex565(PALETTE[useColor]);
        int a = sx < ex ? sx : ex, b = sx < ex ? ex : sx, d = sy < ey ? sy : ey, e = sy < ey ? ey : sy;
        if (tool == LINE) c.thickLine(cr.x + sx * Z, cr.y + sy * Z, cr.x + ex * Z, cr.y + ey * Z, Z, col);
        else if (tool == OVAL) {
          float ox = (a + b) / 2.0f, oy = (d + e) / 2.0f, rx = (b - a) / 2.0f + 0.5f, ry = (e - d) / 2.0f + 0.5f;
          for (int i = 0; i < 180; i++) {
            float t = i * 3.14159265f / 90;
            c.fillRect(cr.x + (int)(ox + rx * cosf(t)) * Z, cr.y + (int)(oy + ry * sinf(t)) * Z, Z, Z, col);
          }
        }
        else if (tool == BOX) c.fillRect(cr.x + a * Z, cr.y + d * Z, (b - a + 1) * Z, (e - d + 1) * Z, col);
        else c.rect(cr.x + a * Z, cr.y + d * Z, (b - a + 1) * Z, (e - d + 1) * Z, col);
      }
    }
    if (!cur.flat) ui::bevel(c, Rect(cr.x - 2, cr.y - 2, cr.w + 4, cr.h + 4), false, false);
    for (int i = 0; i < 16; i++) {
      Rect sw = swatch(i);
      c.fillRect(sw, hex565(PALETTE[i]));
      c.rect(sw, cur.dark);
      if (i == color) c.rect(sw.inset(-2), cur.text);
    }
    Rect cc = curColor();
    c.fillRect(cc, hex565(PALETTE[color]));
    ui::bevel(c, cc, false);
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    if (!img) return;
    Rect cr = canvasR();
    int px = (x - cr.x) / Z, py = (y - cr.y) / Z;
    if (e.type == EV_DOWN) {
      for (int i = 0; i < A_COUNT; i++)
        if (btnR(i).contains(x, y)) {
          down = i;
          invalidate(btnR(i));
          return;
        }
      for (int i = 0; i < 16; i++)
        if (swatch(i).contains(x, y)) {
          color = i;
          invalidate(Rect(0, PH * Z + 6, clientW(), clientH() - PH * Z - 6));
          return;
        }
      if (cr.contains(x, y)) {
        useColor = (e.button == BTN_RIGHT || tool == ERASE) ? 8 : color;
        snapshot();
        if (tool == FILL) {
          flood(px, py, useColor);
          invalidate(cr);
          return;
        }
        drawing = true;
        sx = lx = ex = px;
        sy = ly = ey = py;
        if (tool == PEN || tool == BRUSH || tool == ERASE) {
          dot(px, py, useColor, tool == PEN ? 0 : 2);
          invalidatePic(px, py, px, py);
        }
      }
      return;
    }
    if (down >= 0) {
      if (e.type == EV_UP) {
        int d = down;
        down = -1;
        invalidate(btnR(d));
        if (btnR(d).contains(x, y)) action(d);
      }
      return;
    }
    if (!drawing) return;
    px = px < 0 ? 0 : px >= PW ? PW - 1 : px;
    py = py < 0 ? 0 : py >= PH ? PH - 1 : py;
    if (e.type == EV_MOVE) {
      if (tool == PEN || tool == BRUSH || tool == ERASE) {
        lineTo(lx, ly, px, py, useColor, tool == PEN ? 0 : 2);
        invalidatePic(lx, ly, px, py);
        lx = px;
        ly = py;
      } else {
        // repaint the old and the new preview area
        int ox = ex, oy = ey;
        ex = px;
        ey = py;
        int a = sx, b = sy;
        int xs[3] = {a, ox, ex}, ys[3] = {b, oy, ey};
        int x0 = xs[0], x1 = xs[0], y0 = ys[0], y1 = ys[0];
        for (int i = 1; i < 3; i++) {
          if (xs[i] < x0) x0 = xs[i];
          if (xs[i] > x1) x1 = xs[i];
          if (ys[i] < y0) y0 = ys[i];
          if (ys[i] > y1) y1 = ys[i];
        }
        int pad = 3;
        invalidatePic(x0, y0, x1, y1, pad);
      }
    } else if (e.type == EV_UP) {
      drawing = false;
      if (tool == LINE || tool == RECT || tool == BOX || tool == OVAL) {
        shape(tool, sx, sy, px, py, useColor);
        invalidate(cr);
      }
      invalidate(btnR(A_UNDO));
    }
  }
};

App *create_paint() { return new PaintApp(); }
