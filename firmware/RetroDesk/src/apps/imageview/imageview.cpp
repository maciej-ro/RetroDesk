// RetroDesk – Pictures: a picture viewer for the SD card (JPEG, PNG, BMP).
// In the window the picture is kept in a buffer; on boards without PSRAM that buffer is smaller and
// drawn with bigger pixels. "Full" shows the picture on the whole screen at full quality: it is
// decoded straight to the display, a few rows at a time, so it needs almost no memory.
// Full screen: click or tap the right half = next, left half = previous, wheel = next / previous,
// right or middle button = back to the window. "Slides" starts a slide show (one picture every 5 s).
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/window/dialogs.h"
#include "../../core/gfx/image.h"
#include "../../core/gfx/display.h"
#include "../../core/gfx/screen.h"
#include "../../core/system/fs.h"
#include "../../core/system/platform.h"
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

using theme::cur;

static const uint32_t SLIDE_MS = 5000;

// Writes full-width rows of a picture to the display in 16-row strips, black around the picture.
class StripWriter {
  static const int SH = 16;
  int W, H, ox, curStrip = -1, which = 0;
  uint16_t *buf[2] = {nullptr, nullptr};

  void clear() { memset(buf[which], 0, (size_t)W * SH * 2); }
  void flush() {
    int y = curStrip * SH, rows = H - y < SH ? H - y : SH;
    display::push(0, y, W, rows, buf[which]);   // push() waits for the previous strip first
  }
  void advance() {
    if (curStrip >= 0) flush();
    curStrip++;
    which ^= 1;
    clear();
  }

 public:
  StripWriter(int w, int h, int offsetX) : W(w), H(h), ox(offsetX) {
    buf[0] = (uint16_t *)malloc((size_t)W * SH * 2);
    buf[1] = (uint16_t *)malloc((size_t)W * SH * 2);
  }
  ~StripWriter() {
    display::sync();
    free(buf[0]);
    free(buf[1]);
  }
  bool ok() const { return buf[0] && buf[1]; }
  void row(int y, const uint16_t *px, int w) {
    if (y < 0 || y >= H) return;
    while (curStrip < y / SH) advance();
    if (ox + w > W) w = W - ox;
    memcpy(buf[which] + (size_t)(y % SH) * W + ox, px, (size_t)w * 2);
  }
  void finish() {   // the rest of the screen below the picture
    if (curStrip < 0) advance();
    while ((curStrip + 1) * SH < H) advance();
    flush();
    display::sync();
  }
};

class ImageViewApp : public App {
  char dir[160] = "";
  std::vector<std::string> files;   // pictures in dir, sorted
  int idx = -1;
  uint16_t *pix = nullptr;          // the picture as shown in the window, pw x ph
  int pw = 0, ph = 0, zoomK = 1;    // drawn zoomK times bigger (boards without PSRAM)
  img::Result info;
  bool pending = false, failed = false, full = false, slides = false;
  uint32_t lastSlide = 0;
  int down = -1;
  enum { B_OPEN, B_PREV, B_NEXT, B_FULL, B_SLIDES, B_COUNT };

  Rect btn(int i) const {
    static const int X[B_COUNT] = {4, 70, 130, 190, 254}, Wd[B_COUNT] = {62, 56, 56, 60, 66};
    return Rect(X[i], 4, Wd[i], 32);
  }
  Rect area() const { return Rect(4, 40, clientW() - 8, clientH() - 40 - 26); }
  Rect statusR() const { return Rect(0, clientH() - 24, clientW(), 24); }
  bool have() const { return idx >= 0 && idx < (int)files.size(); }
  std::string path() const {
    char p[240];
    fsx::join(p, sizeof(p), dir, files[idx].c_str());
    return p;
  }
  void freePix() {
    if (pix) plat::bigFree(pix);
    pix = nullptr;
    pw = ph = 0;
  }

  void scan(const char *selectName) {
    files.clear();
    idx = -1;
    std::vector<fsx::Entry> items;
    fsx::list(dir, items);
    for (auto &e : items)
      if (!e.dir && img::isPicture(e.name)) {
        if (selectName && !strcmp(e.name, selectName)) idx = files.size();
        files.push_back(e.name);
      }
    if (idx < 0 && !files.empty()) idx = 0;
  }

  // Decode the current picture into the window buffer (called from onTick so "Loading…" shows first)
  void decodeWindow() {
    pending = false;
    failed = false;
    freePix();
    if (!have()) return;
    std::string p = path();
    Rect a = area();
    if (!img::probe(p.c_str(), info)) {
      failed = true;
      invalidate();
      return;
    }
    // How big may the buffer be? Leave room for the decoder itself (about 60 KB for a JPEG).
    size_t room = plat::bigAllocMax();
    room = room > 80 * 1024 ? room - 80 * 1024 : 0;
    int w, h;
    zoomK = 1;
    for (;; zoomK++) {
      img::fitSize(info.srcW, info.srcH, a.w / zoomK, a.h / zoomK, 4, w, h);
      if ((size_t)w * h * 2 <= room || zoomK >= 6) break;
    }
    pix = (uint16_t *)plat::bigAlloc((size_t)w * h * 2);
    if (!pix) {
      snprintf(info.err, sizeof(info.err), "Not enough memory");
      failed = true;
      invalidate();
      return;
    }
    pw = w;
    ph = h;
    uint16_t *dst = pix;
    int stride = w;
    bool ok = img::decode(p.c_str(), a.w / zoomK, a.h / zoomK, 4, 0x202020,
                          [dst, stride, h](int y, int n, int w, const uint16_t *px) {
                            for (int i = 0; i < n && y + i < h; i++) memcpy(dst + (size_t)(y + i) * stride, px + (size_t)i * w, (size_t)(w < stride ? w : stride) * 2);
                          }, info);
    if (!ok) {
      freePix();
      failed = true;
    }
    char t[48];
    snprintf(t, sizeof(t), "%.40s", files[idx].c_str());
    setTitle(t);
    invalidate();
  }

  void step(int d) {
    if (files.empty()) return;
    idx = (idx + d + files.size()) % files.size();
    if (full) drawFull();
    else {
      pending = true;
      invalidate(statusR());
    }
  }

  // ---- full screen ---------------------------------------------------------------------------
  void drawFull() {
    if (!have()) return;
    int W = display::width(), H = display::height();
    std::string p = path();
    img::Result r;
    if (!img::probe(p.c_str(), r)) {
      info = r;
      exitFull();
      return;
    }
    int w, h;
    img::fitSize(r.srcW, r.srcH, W, H, 4, w, h);
    w &= ~1;   // even widths and positions for the AMOLED panels
    if (w < 2) w = 2;
    int ox = ((W - w) / 2) & ~1, oy = (H - h) / 2;
    StripWriter out(W, H, ox);
    if (!out.ok()) {
      snprintf(info.err, sizeof(info.err), "Not enough memory for full screen");
      exitFull();
      return;
    }
    bool ok = img::decode(p.c_str(), w, H, 4, 0x000000, [&out, oy](int y, int n, int w, const uint16_t *px) {
      for (int i = 0; i < n; i++) out.row(oy + y + i, px + (size_t)i * w, w);
    }, r);
    out.finish();
    info = r;
    lastSlide = plat::millis();
    if (!ok) exitFull();
  }
  void enterFull(bool slideShow) {
    if (!have() || full) return;
    full = true;
    slides = slideShow;
    freePix();   // full screen needs the memory, the window picture is decoded again afterwards
    int wid = win->id;
    wm::beginExclusive([wid](const InputEvent &e) {
      if (Window *w = wm::findWindow(wid)) ((ImageViewApp *)w->app)->fullInput(e);
      else wm::endExclusive();
    });
    drawFull();
  }
  void exitFull() {
    if (!full) return;
    full = slides = false;
    wm::endExclusive();
    pending = true;
    invalidate();
  }

 public:
  void fullInput(const InputEvent &e) {
    if (e.type == EV_WHEEL) step(e.wheel > 0 ? -1 : 1);
    else if (e.type == EV_DOWN) {
      if (e.button == BTN_MIDDLE || e.button == BTN_RIGHT) exitFull();
      else if (e.button == BTN_LEFT) {
        slides = false;
        step(e.x >= display::width() / 2 ? 1 : -1);
      }
    }
  }

  void open(const char *p) {
    snprintf(dir, sizeof(dir), "%s", p);
    fsx::parent(dir);
    scan(fsx::baseName(p));
    pending = true;
    invalidate();
  }

  void onOpen() override {
    fsx::join(dir, sizeof(dir), fsx::root(), "Pictures");
    scan(nullptr);
    pending = have();
    setTitle("Pictures");
  }
  bool onClose() override {
    if (full) exitFull();
    freePix();
    return true;
  }
  bool onBack() override {
    if (full) {
      exitFull();
      return true;
    }
    return false;
  }
  uint16_t tickInterval() override { return 60; }
  void onTick(uint32_t now) override {
    if (full) {
      if (slides && now - lastSlide >= SLIDE_MS) step(1);
      return;
    }
    if (pending) decodeWindow();
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    static const char *L[B_COUNT] = {"Open", "Prev", "Next", "Full", "Slides"};
    for (int i = 0; i < B_COUNT; i++) ui::button(c, btn(i), L[i], down == i, i == B_OPEN || (have() && (i < B_PREV || i > B_NEXT || files.size() > 1)));
    Rect a = area();
    c.fillRect(a, hex565(0x202020));
    if (!cur.flat) ui::bevel(c, a, false);
    if (pix) {
      int dw = pw * zoomK, dh = ph * zoomK;
      int x0 = a.x + (a.w - dw) / 2, y0 = a.y + (a.h - dh) / 2;
      if (zoomK == 1) c.blit(x0, y0, pw, ph, pix, pw);
      else {
        // only the rows inside the clip are expanded
        Rect cl = c.clip();
        int top = cl.y - c.originY() - y0, bot = cl.bottom() - c.originY() - y0;
        int r0 = top < 0 ? 0 : top / zoomK, r1 = bot / zoomK + 1;
        if (r1 > ph) r1 = ph;
        std::vector<uint16_t> line((size_t)dw);
        for (int r = r0; r < r1; r++) {
          const uint16_t *src = pix + (size_t)r * pw;
          for (int x = 0; x < dw; x++) line[x] = src[x / zoomK];
          for (int k = 0; k < zoomK; k++) c.blit(x0, y0 + r * zoomK + k, dw, 1, line.data(), dw);
        }
      }
    } else {
      const char *msg = pending ? "Loading…" : failed ? info.err : files.empty() ? "No pictures here – click Open" : "";
      c.textAligned(a, msg, font_ui, hex565(0xC0C0C0));
    }
    // status line
    char st[120];
    if (!have()) snprintf(st, sizeof(st), "JPEG, PNG and BMP pictures from the SD card");
    else if (pending) snprintf(st, sizeof(st), "%d / %d  ·  %.40s", idx + 1, (int)files.size(), files[idx].c_str());
    else snprintf(st, sizeof(st), "%d / %d  ·  %d×%d %s%s", idx + 1, (int)files.size(), info.srcW, info.srcH, info.type, zoomK > 1 ? "  ·  Full shows it sharper" : "");
    Rect sr = statusR();
    c.textAligned(Rect(sr.x + 10, sr.y, sr.w - 20, sr.h), st, font_ui, cur.text, ALIGN_LEFT);
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    int hit = -1;
    for (int i = 0; i < B_COUNT; i++)
      if (btn(i).contains(x, y)) hit = i;
    if (e.type == EV_DOWN && e.button == BTN_LEFT) {
      if (hit >= 0) {
        down = hit;
        invalidate(Rect(0, 0, clientW(), 40));
      } else if (area().contains(x, y) && pix)
        enterFull(false);   // click on the picture = full screen
      return;
    }
    if (e.type == EV_WHEEL && area().contains(x, y)) {
      step(e.wheel > 0 ? -1 : 1);
      return;
    }
    if (e.type == EV_UP && down >= 0) {
      int d = down;
      down = -1;
      invalidate(Rect(0, 0, clientW(), 40));
      if (d != hit) return;
      if (d == B_OPEN) {
        int wid = win->id;
        dialogs::openFile("Open picture", dir, "jpg,jpeg,png,bmp", [wid](const char *p) {
          if (Window *w = wm::findWindow(wid)) ((ImageViewApp *)w->app)->open(p);
        });
      } else if (d == B_PREV) step(-1);
      else if (d == B_NEXT) step(1);
      else if (d == B_FULL) enterFull(false);
      else if (d == B_SLIDES) enterFull(true);
    }
  }
};

App *create_imageview() { return new ImageViewApp(); }

void imageview_open(const char *path) {
  Window *w = wm::openById("pictures");
  if (w && w->app) ((ImageViewApp *)w->app)->open(path);
}
