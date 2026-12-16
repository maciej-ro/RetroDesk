// RetroDesk – boot screen. Drawn as a "scene" like the desktop, so it also works on boards
// without a frame buffer: each change repaints only its own area.
#include "boot.h"
#include "platform.h"
#include "../gfx/screen.h"
#include "../ui/icons.h"
#include <stdio.h>
#include <string.h>

namespace boot {
static const int MAXL = 14, TOP = 134, LINE_H = 24;
struct Line {
  char name[24], detail[40], time[12];
  bool ok;
};
static Line lines[MAXL];
static int nLines = 0, pct = 0;
static char doneText[40] = "";
static uint32_t t0 = 0, tLast = 0;

static void scene(Canvas &c) {
  int W = screen::width(), H = screen::height();
  c.fillRect(c.clip(), 0x0000);
  c.icon(W / 2 - 96, 26, ICON_LOGO, 5);
  c.text(W / 2 - 20, 36, "RetroDesk", font_big, 0xFFFF);
  c.text(W / 2 - 18, 78, "retro desktop", font_ui, hex565(0x8A93AB));
  c.hline(30, 122, W - 60, hex565(0x2B3250));
  for (int i = 0; i < nLines; i++) {
    const Line &l = lines[i];
    int y = TOP + i * LINE_H;
    if (y + LINE_H < c.clip().y || y > c.clip().bottom()) continue;
    c.text(30, y, l.ok ? "[  OK  ]" : "[ FAIL ]", font_mono, l.ok ? hex565(0x3CDC6A) : hex565(0xFF5C5C));
    c.text(118, y, l.name, font_mono, 0xFFFF);
    c.text(118 + Canvas::textWidth(l.name, font_mono) + 12, y, l.detail, font_mono, hex565(0x8A93AB));
    c.text(W - 30 - Canvas::textWidth(l.time, font_mono), y, l.time, font_mono, hex565(0x5ED0F0));
  }
  if (doneText[0]) c.text(30, H - 56, doneText, font_mono, hex565(0xF5D33B));
  c.fillRect(30, H - 30, W - 60, 10, hex565(0x1D2131));
  c.fillRect(30, H - 30, (W - 60) * pct / 100, 10, hex565(0x4C8DFF));
}

void begin() {
  nLines = 0;
  pct = 0;
  doneText[0] = 0;
  t0 = tLast = plat::millis();
  screen::setScene(scene);
  screen::showCursor(false);
  screen::paint(Rect(0, 0, screen::width(), screen::height()));
}

void step(const char *name, bool ok, const char *detail) {
  if (nLines >= MAXL) return;
  uint32_t now = plat::millis();
  Line &l = lines[nLines];
  snprintf(l.name, sizeof(l.name), "%s", name);
  snprintf(l.detail, sizeof(l.detail), "%s", detail ? detail : "");
  snprintf(l.time, sizeof(l.time), "%.2f s", (now - tLast) / 1000.0f);
  l.ok = ok;
  tLast = now;
  nLines++;
  screen::paint(Rect(0, TOP + (nLines - 1) * LINE_H, screen::width(), LINE_H));
}

void progress(int p) {
  pct = p;
  screen::paint(Rect(30, screen::height() - 30, screen::width() - 60, 10));
}

void finish() {
  snprintf(doneText, sizeof(doneText), "Ready in %.2f s", (plat::millis() - t0) / 1000.0f);
  screen::paint(Rect(0, screen::height() - 56, screen::width(), 24));
  progress(100);
  plat::delayMs(700);
  screen::showCursor(true);
}
}  // namespace boot
