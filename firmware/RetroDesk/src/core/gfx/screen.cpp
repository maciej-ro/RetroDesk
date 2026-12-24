// RetroDesk – scene rendering (frame buffer or strips), cursor and outline overlays
#include "screen.h"
#include "display.h"
#include "../system/platform.h"
#include <string.h>
#include <stdlib.h>

namespace screen {

static int W = 0, H = 0;
static SceneFn scene = nullptr;
static uint16_t *fbuf = nullptr;          // full frame buffer (PSRAM) or nullptr
static const int STRIP = 24;              // rows per transfer
static uint16_t *strip[2] = {nullptr, nullptr};
static int stripIdx = 0;
static uint32_t pixels = 0;

// ---- cursor sprites: 0 = transparent, 1 = black, 2 = white ---------------------------------
static const int CW = 18, CH = 27;
static uint8_t cursorArrow[CH][CW], cursorMove[CH][CW], cursorBusy[CH][CW], cursorHand[CH][CW];
static uint8_t (*cur)[CW] = cursorArrow;
static int hotX = 1, hotY = 1;
static int cx = 0, cy = 0;
static bool visible = true;
static Rect outline;

static bool inside(const float *px, const float *py, int n, float x, float y) {
  bool c = false;
  for (int i = 0, j = n - 1; i < n; j = i++)
    if (((py[i] > y) != (py[j] > y)) && (x < (px[j] - px[i]) * (y - py[i]) / (py[j] - py[i]) + px[i])) c = !c;
  return c;
}

static void addOutline(uint8_t (*m)[CW]) {   // black border around the white shape
  static uint8_t t[CH][CW];
  memcpy(t, m, sizeof(t));
  for (int y = 0; y < CH; y++)
    for (int x = 0; x < CW; x++) {
      if (t[y][x]) continue;
      static const int8_t D[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
      for (auto &d : D) {
        int nx = x + d[0], ny = y + d[1];
        if (nx >= 0 && ny >= 0 && nx < CW && ny < CH && t[ny][nx] == 2) { m[y][x] = 1; break; }
      }
    }
}

static void buildCursors() {
  const float ax[] = {1, 1, 5.5f, 9.5f, 12.5f, 8.8f, 15};
  const float ay[] = {1, 21, 16.8f, 25, 23.8f, 15.6f, 15.6f};
  memset(cursorArrow, 0, sizeof(cursorArrow));
  for (int y = 0; y < CH; y++)
    for (int x = 0; x < CW; x++)
      if (inside(ax, ay, 7, x + 0.5f, y + 0.5f)) cursorArrow[y][x] = 2;
  addOutline(cursorArrow);
  memset(cursorMove, 0, sizeof(cursorMove));
  for (int i = 2; i < 17; i++) cursorMove[9][i] = cursorMove[i][9] = cursorMove[8][i] = cursorMove[i][8] = 2;
  for (int k = 0; k < 4; k++)
    for (int j = -k; j <= k; j++) {
      cursorMove[1 + k][8 + j] = cursorMove[1 + k][9 + j] = 2;
      cursorMove[17 - k][8 + j] = cursorMove[17 - k][9 + j] = 2;
      cursorMove[8 + j][1 + k] = cursorMove[9 + j][1 + k] = 2;
      cursorMove[8 + j][17 - k] = cursorMove[9 + j][17 - k] = 2;
    }
  addOutline(cursorMove);
  memset(cursorBusy, 0, sizeof(cursorBusy));
  for (int y = 2; y < 22; y++) {
    int half = y < 12 ? 7 - (y - 2) * 6 / 10 : 1 + (y - 12) * 6 / 9;
    for (int x = 9 - half; x <= 8 + half; x++) cursorBusy[y][x] = 2;
  }
  addOutline(cursorBusy);
  memset(cursorHand, 0, sizeof(cursorHand));
  for (int y = 1; y < 12; y++) for (int x = 6; x < 10; x++) cursorHand[y][x] = 2;
  for (int y = 9; y < 22; y++) for (int x = 3; x < 16; x++) cursorHand[y][x] = 2;
  addOutline(cursorHand);
}

bool begin(int w, int h, bool allowFrameBuffer) {
  W = w;
  H = h;
  if (allowFrameBuffer) fbuf = (uint16_t *)plat::bigAlloc((size_t)W * H * 2);
  for (int i = 0; i < 2; i++) {
    strip[i] = (uint16_t *)malloc((size_t)W * STRIP * 2);   // internal RAM, DMA capable
    if (!strip[i]) return false;
  }
  if (fbuf) memset(fbuf, 0, (size_t)W * H * 2);
  buildCursors();
  cx = W / 2;
  cy = H / 2;
  return true;
}

bool hasFrameBuffer() { return fbuf != nullptr; }
int width() { return W; }
int height() { return H; }
void setScene(SceneFn fn) { scene = fn; }
uint32_t paintedPixels() { return pixels; }
bool cursorVisible() { return visible; }
Rect cursorRect() { return Rect(cx - hotX, cy - hotY, CW, CH); }

// Draw the overlays (outline, cursor) into a block that covers screen area `a`
static void overlays(uint16_t *buf, const Rect &a) {
  if (!outline.empty() && outline.overlaps(a)) {
    const Rect &o = outline;
    Rect edges[4] = {Rect(o.x, o.y, o.w, 2), Rect(o.x, o.bottom() - 2, o.w, 2), Rect(o.x, o.y, 2, o.h), Rect(o.right() - 2, o.y, 2, o.h)};
    for (const Rect &e : edges) {
      Rect v = e.intersect(a);
      for (int y = v.y; y < v.bottom(); y++)
        for (int x = v.x; x < v.right(); x++) buf[(y - a.y) * a.w + (x - a.x)] = ((x + y) >> 1) & 1 ? 0xFFFF : 0x0000;   // dotted
    }
  }
  if (visible) {
    Rect cr = cursorRect().intersect(a);
    for (int y = cr.y; y < cr.bottom(); y++)
      for (int x = cr.x; x < cr.right(); x++) {
        uint8_t v = cur[y - (cy - hotY)][x - (cx - hotX)];
        if (v) buf[(y - a.y) * a.w + (x - a.x)] = v == 1 ? 0x0000 : 0xFFFF;
      }
  }
}

void paint(const Rect &rIn) {
  Rect r = rIn.intersect(Rect(0, 0, W, H));
  if (r.empty() || !scene) return;
  // Even coordinates and sizes for AMOLED controllers
  int x0 = r.x & ~1, y0 = r.y & ~1;
  int x1 = (r.right() + 1) & ~1, y1 = (r.bottom() + 1) & ~1;
  if (x1 > W) x1 = W;
  if (y1 > H) y1 = H;
  int w = x1 - x0;
  if (fbuf) {   // 1. draw the scene into the frame buffer
    Canvas c(fbuf, W, H, W);
    c.setClip(Rect(x0, y0, w, y1 - y0));
    scene(c);
  }
  for (int y = y0; y < y1; y += STRIP) {
    int h = (y + STRIP <= y1) ? STRIP : y1 - y;
    uint16_t *buf = strip[stripIdx];
    stripIdx ^= 1;
    Rect a(x0, y, w, h);
    if (fbuf) {   // 2a. copy from the frame buffer
      for (int j = 0; j < h; j++) memcpy(buf + j * w, fbuf + (y + j) * W + x0, w * 2);
    } else {      // 2b. render this strip directly
      Canvas c(buf, w, h, w, x0, y);
      scene(c);
    }
    overlays(buf, a);
    display::push(x0, y, w, h, buf);   // may run in the background while we draw the next strip
    pixels += w * h;
  }
}

void moveCursor(int x, int y) {
  if (x == cx && y == cy) return;
  Rect old = cursorRect();
  cx = x;
  cy = y;
  Rect now = cursorRect();
  if (old.overlaps(now)) paint(old.unite(now));
  else {
    paint(old);
    paint(now);
  }
  display::sync();
}

void setCursor(CursorShape s) {
  uint8_t (*n)[CW] = s == CURSOR_MOVE ? cursorMove : s == CURSOR_BUSY ? cursorBusy : s == CURSOR_HAND ? cursorHand : cursorArrow;
  if (n == cur) return;
  Rect old = cursorRect();
  cur = n;
  hotX = (s == CURSOR_MOVE || s == CURSOR_BUSY) ? 9 : (s == CURSOR_HAND) ? 7 : 1;
  hotY = (s == CURSOR_MOVE) ? 9 : (s == CURSOR_BUSY) ? 12 : 1;
  paint(old.unite(cursorRect()));
}

void showCursor(bool on) {
  if (on == visible) return;
  visible = on;
  paint(cursorRect());
}

void setOutline(const Rect &r) {
  Rect old = outline;
  outline = r;
  // Repaint only the four edges of the old and new outline
  const Rect *rs[2] = {&old, &outline};
  for (const Rect *o : rs) {
    if (o->empty()) continue;
    paint(Rect(o->x, o->y, o->w, 2));
    paint(Rect(o->x, o->bottom() - 2, o->w, 2));
    paint(Rect(o->x, o->y, 2, o->h));
    paint(Rect(o->right() - 2, o->y, 2, o->h));
  }
}

}  // namespace screen
