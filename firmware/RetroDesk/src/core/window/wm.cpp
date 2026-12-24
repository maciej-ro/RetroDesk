// RetroDesk – window manager implementation.
//
// Rendering model: every change marks a "dirty" rectangle. render() redraws only those
// rectangles into the frame buffer (desktop -> windows bottom to top -> taskbar -> menus)
// and sends them to the display (screen::paint). The mouse cursor is an overlay.
#include "../gfx/display.h"
#include "wm.h"
#include "../audio/sound.h"
#include "../gfx/screen.h"
#include "../system/platform.h"
#include "../system/net.h"
#include "saver.h"
#include <string.h>
#include <stdio.h>
#include <algorithm>
#include <stdlib.h>

using namespace metrics;
using theme::cur;

// ------------------------------------------------------------------------------------------
// App helpers (declared in app.h)
void App::invalidate() {
  if (win) wm::invalidateWindow(win);
}
void App::invalidate(const Rect &r) {
  if (win) wm::invalidateClient(win, r);
}
int App::clientW() const { return win ? win->client().w : 0; }
int App::clientH() const { return win ? win->client().h : 0; }
void App::setTitle(const char *t) {
  if (!win) return;
  strncpy(win->title, t, sizeof(win->title) - 1);
  win->title[sizeof(win->title) - 1] = 0;
  wm::invalidate(Rect(win->frame.x, win->frame.y, win->frame.w, TITLE_H + BORDER));
  wm::invalidate(Rect(0, screen::height() - TASKBAR_H, screen::width(), TASKBAR_H));
}
void App::close() {
  if (win) wm::close(win);
}

Rect Window::client() const { return Rect(frame.x + BORDER, frame.y + BORDER + TITLE_H, frame.w - 2 * BORDER, frame.h - 2 * BORDER - TITLE_H); }

// ------------------------------------------------------------------------------------------
namespace wm {

static int W, H;
static int inset = 0;                       // keep taskbar ends away from rounded corners
static bool outlineDrag = false;            // move windows as an outline (slow boards)
static Rect dragRect;
static std::vector<Window *> wins;          // bottom ... top (last = active)
static std::vector<Rect> dirty;
static int nextId = 1;

// Pointer state
static Window *dragWin = nullptr;
static int dragDX = 0, dragDY = 0;
static Window *captureWin = nullptr;         // window that receives mouse until button up
static Window *btnWin = nullptr;             // title button being pressed
static int btnKind = 0;                      // 1 = close, 2 = minimize
static bool btnInside = false;
static int pressedTask = -1;                 // taskbar button held
static bool startPressed = false;
static uint32_t lastClickT = 0;
static int lastClickX = -100, lastClickY = -100;

// Desktop icons
struct DeskIcon {
  const AppInfo *app;
  Rect r;
};
static std::vector<DeskIcon> deskIcons;
static int deskSel = -1;

// Menus
struct Menu {
  Rect r;
  std::vector<MenuItem> items;
  int hover = -1;
  bool banner = false;
};
static std::vector<Menu> menus;
static std::function<void(int)> menuPick;
static std::function<std::vector<MenuItem>(int)> menuSub;   // builds submenu items
static bool startOpen = false;
// A menu opened by a button press must not pick an item when that same button is released
// on the spot (right-click on the desktop, click on Start). Dragging to an item still works.
static bool ignoreUp = false;
static int openX = 0, openY = 0;

// Tray state that triggers a redraw when it changes
static int lastMin = -1, lastBat = -2;
static input::MouseState lastMouse = input::MOUSE_OFF;
static int saverIdle = 0, saverKind = 0;   // minutes, kind
static bool saverOn = false;
static uint32_t saverFrame = 0, saverStart = 0;

static Rect taskbarRect() { return Rect(0, H - TASKBAR_H, W, TASKBAR_H); }
Rect workArea() { return Rect(0, 0, W, H - TASKBAR_H); }
static Rect startBtnRect() { return Rect(3 + inset, H - TASKBAR_H + 4, 100, TASKBAR_H - 7); }
static Rect trayRect() { return Rect(W - 194 - inset, H - TASKBAR_H + 4, 191, TASKBAR_H - 7); }

// ------------------------------------------------------------------------------------------
// Dirty rectangles
void invalidate(const Rect &rIn) {
  Rect r = rIn.intersect(Rect(0, 0, W, H));
  if (r.empty()) return;
  // Merge with any overlapping rectangle (repeat until stable)
  bool merged = true;
  while (merged) {
    merged = false;
    for (size_t i = 0; i < dirty.size(); i++) {
      Rect grown(dirty[i].x - 4, dirty[i].y - 4, dirty[i].w + 8, dirty[i].h + 8);
      if (grown.overlaps(r)) {
        r = r.unite(dirty[i]);
        dirty.erase(dirty.begin() + i);
        merged = true;
        break;
      }
    }
  }
  dirty.push_back(r);
  if (dirty.size() > 12) {   // too many pieces: one bounding box is cheaper
    Rect all;
    for (auto &d : dirty) all = all.unite(d);
    dirty.clear();
    dirty.push_back(all);
  }
}
void invalidateAll() { invalidate(Rect(0, 0, W, H)); }
void invalidateWindow(Window *w) { invalidate(w->frame); }
void invalidateClient(Window *w, const Rect &r) {
  Rect c = w->client();
  invalidate(Rect(c.x + r.x, c.y + r.y, r.w, r.h).intersect(c));
}
static void invalidateTaskbar() { invalidate(taskbarRect()); }

// ------------------------------------------------------------------------------------------
// Desktop
static void layoutDesktop() {
  deskIcons.clear();
  static const char *ids[] = {"system", "files", "wifi", "browser", "pictures", "calc", "settings", "text", "paint", "mines", "vscript", "about"};
  int x = 10 + inset / 2, y = 10 + inset / 2;
  for (const char *id : ids) {
    const AppInfo *a = apps::find(id);
    if (!a || !a->create) continue;   // only apps that exist
    deskIcons.push_back({a, Rect(x, y, 88, 78)});
    y += 84;
    if (y + 78 > H - TASKBAR_H) {
      y = 10 + inset / 2;
      x += 92;
    }
  }
}

// Desktop icons are 88 px wide: long names get a shorter label
static const char *deskLabel(const AppInfo *a) {
  if (!strcmp(a->id, "mines")) return "Mines";
  return a->title;
}

static void drawDesktop(Canvas &c) {
  Rect clip = c.clip();
  if (cur.desktopPattern) c.dither(clip.x, clip.y, clip.w, clip.h, cur.desktop, cur.desktop2);
  else {
    // Vertical gradient; only the rows inside the clip are drawn
    for (int y = clip.y; y < clip.bottom(); y++) c.hline(clip.x, y, clip.w, blend565(cur.desktop, cur.desktop2, y * 255 / H));
  }
  for (size_t i = 0; i < deskIcons.size(); i++) {
    const DeskIcon &d = deskIcons[i];
    if (!d.r.overlaps(clip)) continue;
    bool sel = (int)i == deskSel;
    c.icon(d.r.x + (d.r.w - 36) / 2, d.r.y + 4, *d.app->icon, 3);
    if (sel) c.blendRect(d.r.x + (d.r.w - 36) / 2, d.r.y + 4, 36, 36, cur.select, 110);
    const char *label = deskLabel(d.app);
    int tw = Canvas::textWidth(label, font_ui);
    Rect lr(d.r.x + (d.r.w - tw) / 2 - 3, d.r.y + 46, tw + 6, font_ui.lineH + 2);
    if (sel) c.fillRect(lr, cur.select);
    else c.text(lr.x + 4, lr.y + 2, label, font_ui, 0x0000);   // shadow
    c.text(lr.x + 3, lr.y + 1, label, font_ui, 0xFFFF);
  }
}

// ------------------------------------------------------------------------------------------
// Windows
static Rect titleBtn(const Window *w, int kind) {   // kind 1 = close, 2 = minimize
  int bw = TITLE_BTN + 4, bh = TITLE_BTN;
  int x = w->frame.right() - BORDER - 3 - bw * kind - (kind == 2 ? 2 : 0);
  int y = w->frame.y + BORDER + (TITLE_H - bh) / 2;
  return Rect(x, y, bw, bh);
}

static void drawFrame(Canvas &c, Window *w, bool activeW) {
  Rect f = w->frame;
  Rect tb(f.x + BORDER, f.y + BORDER, f.w - 2 * BORDER, TITLE_H - 1);
  if (cur.flat) {
    c.fillRoundRect(f.x, f.y, f.w, f.h, cur.radius, cur.face);
    c.fillRoundRect(f.x, f.y, f.w, TITLE_H + BORDER + 6, cur.radius, activeW ? cur.titleA1 : cur.titleI1);
    c.fillRect(f.x, f.y + TITLE_H + BORDER, f.w, 6, cur.face);
    c.roundRect(f.x, f.y, f.w, f.h, cur.radius, activeW ? cur.accent : cur.light);
  } else {
    c.fillRect(f, cur.face);
    ui::bevel(c, f, true);
    c.gradientH(tb.x, tb.y, tb.w, tb.h, activeW ? cur.titleA1 : cur.titleI1, activeW ? cur.titleA2 : cur.titleI2);
  }
  int tx = tb.x + 4;
  if (w->icon) {
    c.icon(tx, tb.y + (tb.h - 24) / 2, *w->icon, 2);
    tx += 30;
  }
  // Title text, cut before the buttons
  Rect old = c.clip();
  c.setClip(old.intersect(Rect(tx, tb.y, titleBtn(w, 2).x - tx - 4, tb.h)));
  c.textAligned(Rect(tx, tb.y, 400, tb.h), w->title, *cur.titleFont, activeW ? cur.titleText : cur.titleTextI, ALIGN_LEFT);
  c.setClip(old);
  for (int k = 1; k <= 2; k++) {
    Rect b = titleBtn(w, k);
    bool down = btnWin == w && btnKind == k && btnInside;
    if (cur.flat) {
      uint16_t bg = k == 1 ? (down ? hex565(0xA02020) : hex565(0xD8404A)) : (down ? cur.shadow : cur.light);
      c.fillRoundRect(b.x, b.y, b.w, b.h, 6, bg);
      if (k == 1) ui::glyphClose(c, b.x + b.w / 2, b.y + b.h / 2, 5, 0xFFFF);
      else ui::glyphMinimize(c, b.x + b.w / 2, b.y + b.h / 2, 5, cur.text);
    } else {
      ui::button(c, b, "", down);
      int d = down ? 1 : 0;
      if (k == 1) ui::glyphClose(c, b.x + b.w / 2 + d, b.y + b.h / 2 + d, 5, 0);
      else ui::glyphMinimize(c, b.x + b.w / 2 + d, b.y + b.h / 2 + d, 5, 0);
    }
  }
}

const std::vector<Window *> &windows() { return wins; }
Window *findWindow(int id) {
  for (Window *w : wins)
    if (w->id == id) return w;
  return nullptr;
}
Window *active() {
  for (int i = (int)wins.size() - 1; i >= 0; i--)
    if (!wins[i]->minimized) return wins[i];
  return nullptr;
}

void focus(Window *w) {
  Window *prev = active();
  auto it = std::find(wins.begin(), wins.end(), w);
  if (it == wins.end()) return;
  wins.erase(it);
  wins.push_back(w);
  if (w->minimized) w->minimized = false;
  if (prev && prev != w) {
    invalidateWindow(prev);
    prev->app->onFocus(false);
  }
  invalidateWindow(w);
  w->app->onFocus(true);
  invalidateTaskbar();
}

Window *open(const AppInfo *info) {
  if (!info || !info->create) return nullptr;
  if (info->single)
    for (Window *w : wins)
      if (w->info == info) {
        focus(w);
        return w;
      }
  Window *w = new Window();
  w->id = nextId++;
  w->info = info;
  w->icon = info->icon;
  strncpy(w->title, info->title, sizeof(w->title) - 1);
  w->title[sizeof(w->title) - 1] = 0;
  int cw = info->w ? info->w : 300, ch = info->h ? info->h : 200;
  int fw = cw + 2 * BORDER, fh = ch + 2 * BORDER + TITLE_H;
  Rect wa = workArea();
  if (fw > wa.w) fw = wa.w;
  if (fh > wa.h) fh = wa.h;
  // Cascade new windows, centered for the first one
  int k = (int)wins.size() % 6;
  int x = (wa.w - fw) / 2 + (k - 2) * 24, y = (wa.h - fh) / 2 + (k - 2) * 20;
  x = std::max(0, std::min(x, wa.w - fw));
  y = std::max(0, std::min(y, wa.h - fh));
  w->frame = Rect(x, y, fw, fh);
  w->app = info->create();
  w->app->win = w;
  Window *prev = active();
  wins.push_back(w);
  if (prev) invalidateWindow(prev);
  w->app->onOpen();
  invalidateWindow(w);
  invalidateTaskbar();
  if (strcmp(info->id, "msg")) snd::play(snd::S_OPEN);   // message boxes play their own sound
  return w;
}

Window *openById(const char *id) { return open(apps::find(id)); }

void close(Window *w) {
  auto it = std::find(wins.begin(), wins.end(), w);
  if (it == wins.end()) return;
  if (!w->app->onClose()) return;
  snd::play(snd::S_CLOSE);
  Rect r = w->frame;
  wins.erase(it);
  if (dragWin == w) dragWin = nullptr;
  if (captureWin == w) captureWin = nullptr;
  if (btnWin == w) btnWin = nullptr;
  delete w->app;
  delete w;
  invalidate(r);
  if (Window *a = active()) invalidateWindow(a);
  invalidateTaskbar();
}

void minimize(Window *w) {
  if (!w->minimized) snd::play(snd::S_MINIMIZE);
  w->minimized = true;
  invalidate(w->frame);
  // Move it to the bottom so the next window becomes active
  auto it = std::find(wins.begin(), wins.end(), w);
  wins.erase(it);
  wins.insert(wins.begin(), w);
  if (Window *a = active()) invalidateWindow(a);
  invalidateTaskbar();
}

static void moveWindow(Window *w, int x, int y) {
  Rect wa = workArea();
  x = std::max(-w->frame.w + 80, std::min(x, wa.w - 80));
  y = std::max(0, std::min(y, wa.h - TITLE_H));
  if (x == w->frame.x && y == w->frame.y) return;
  Rect old = w->frame;
  w->frame.x = x;
  w->frame.y = y;
  invalidate(old.unite(w->frame));
}

// ------------------------------------------------------------------------------------------
// Taskbar
static std::vector<Rect> taskButtons() {
  std::vector<Rect> r;
  int x0 = startBtnRect().right() + 6, x1 = trayRect().x - 6;
  int n = (int)wins.size();
  if (!n) return r;
  int bw = std::min(150, (x1 - x0) / n - 4);
  for (int i = 0; i < n; i++) r.push_back(Rect(x0 + i * (bw + 4), H - TASKBAR_H + 4, bw, TASKBAR_H - 7));
  return r;
}

static void drawBattery(Canvas &c, int x, int y, int pct) {
  uint16_t fg = cur.text;
  c.rect(x, y, 22, 12, fg);
  c.fillRect(x + 22, y + 3, 2, 6, fg);
  if (pct >= 0) {
    uint16_t col = pct < 15 ? hex565(0xE0383C) : pct < 35 ? hex565(0xF0A020) : hex565(0x2EAA4A);
    c.fillRect(x + 2, y + 2, 18 * pct / 100, 8, col);
  }
}

static void drawTaskbar(Canvas &c) {
  Rect tb = taskbarRect();
  c.fillRect(tb, cur.taskbar);
  if (cur.flat) c.hline(0, tb.y, W, cur.light);
  else {
    c.hline(0, tb.y, W, cur.face);
    c.hline(0, tb.y + 1, W, cur.light);
  }
  // Start button
  Rect sb = startBtnRect();
  bool sDown = startOpen || startPressed;
  if (cur.flat) c.fillRoundRect(sb.x, sb.y, sb.w, sb.h, cur.radius, sDown ? cur.accent : cur.face);
  else ui::button(c, sb, "", sDown);
  int d = sDown && !cur.flat ? 1 : 0;
  c.icon(sb.x + 6 + d, sb.y + (sb.h - 24) / 2 + d, ICON_LOGO, 2);
  c.textAligned(Rect(sb.x + 36 + d, sb.y + d, sb.w - 38, sb.h), "Start", font_ui_b, sDown && cur.flat ? 0xFFFF : cur.text, ALIGN_LEFT);
  // Window buttons
  std::vector<Rect> tbtn = taskButtons();
  Window *act = active();
  for (size_t i = 0; i < wins.size(); i++) {
    Window *w = wins[i];
    Rect r = tbtn[i];
    bool down = (w == act) || pressedTask == (int)i;
    if (cur.flat) {
      c.fillRoundRect(r.x, r.y, r.w, r.h, cur.radius, down ? cur.light : cur.face);
      if (w == act) c.fillRect(r.x + 8, r.bottom() - 3, r.w - 16, 3, cur.accent);
    } else {
      c.fillRect(r, down ? cur.light : cur.face);
      if (down) c.dither(r.x + 2, r.y + 2, r.w - 4, r.h - 4, cur.face, cur.light);
      ui::bevel(c, r, !down);
    }
    int dd = down && !cur.flat ? 1 : 0;
    if (w->icon) c.icon(r.x + 5 + dd, r.y + (r.h - 24) / 2 + dd, *w->icon, 2);
    Rect old = c.clip();
    c.setClip(old.intersect(Rect(r.x + 32, r.y, r.w - 36, r.h)));
    c.textAligned(Rect(r.x + 33 + dd, r.y + dd, 400, r.h), w->title, w == act ? font_ui_b : font_ui, w->minimized ? cur.textDim : cur.text, ALIGN_LEFT);
    c.setClip(old);
  }
  // Tray: mouse state, battery, clock
  Rect tr = trayRect();
  if (cur.flat) c.fillRoundRect(tr.x, tr.y, tr.w, tr.h, cur.radius, cur.face);
  else ui::bevel(c, tr, false, false);
  // Wi-Fi bars
  {
    net::State ws = net::state();
    int lvl = 0, rs = net::rssi();
    if (ws == net::CONNECTED) lvl = rs >= -55 ? 4 : rs >= -65 ? 3 : rs >= -75 ? 2 : 1;
    bool wblink = ws == net::CONNECTING && (plat::millis() / 600) % 2;
    for (int i = 0; i < 4; i++) {
      uint16_t col = i < lvl ? cur.text : wblink ? cur.textDim : (cur.flat ? cur.light : cur.shadow);
      c.fillRect(tr.x + 6 + i * 5, tr.y + tr.h / 2 + 7 - (i + 1) * 3 - 2, 3, (i + 1) * 3 + 2, col);
    }
  }
  input::MouseState ms = input::mouseState();
  bool blink = ms == input::MOUSE_SEARCHING && (plat::millis() / 600) % 2;
  if (!blink) c.icon(tr.x + 30, tr.y + (tr.h - 24) / 2, ICON_MOUSE, 2, ms != input::MOUSE_CONNECTED);
  int bat = plat::batteryPct();
  int x = tr.x + 58;
  if (bat >= 0) {
    drawBattery(c, x, tr.y + (tr.h - 12) / 2, bat);
    char b[12];
    snprintf(b, sizeof(b), "%d%%", bat);
    x += 28;
    x += c.textAligned(Rect(x, tr.y, 60, tr.h), b, font_ui, cur.text, ALIGN_LEFT);
  }
  struct tm t;
  char clk[8] = "--:--";
  if (plat::localTime(&t)) snprintf(clk, sizeof(clk), "%d:%02d", t.tm_hour, t.tm_min);
  c.textAligned(Rect(tr.x, tr.y, tr.w - 8, tr.h), clk, font_ui, cur.text, ALIGN_RIGHT);
}

// ------------------------------------------------------------------------------------------
// Menus
static int itemH(const MenuItem &it) { return it.id == -1 ? 10 : MENU_ITEM_H; }

static Rect layoutMenu(Menu &m, int x, int y, bool upward) {
  int w = 120;
  for (auto &it : m.items)
    if (it.id != -1) w = std::max(w, Canvas::textWidth(it.label, font_ui) + 36 + 40 + (m.banner ? 30 : 0));
  int h = 6;
  for (auto &it : m.items) h += itemH(it);
  if (upward) y -= h;
  x = std::max(0, std::min(x, W - w));
  y = std::max(0, std::min(y, H - TASKBAR_H - h));
  m.r = Rect(x, y, w, h);
  return m.r;
}

static Rect itemRect(const Menu &m, int idx) {
  int y = m.r.y + 3;
  for (int i = 0; i < idx; i++) y += itemH(m.items[i]);
  int x0 = m.r.x + 3 + (m.banner ? 30 : 0);
  return Rect(x0, y, m.r.right() - 3 - x0, itemH(m.items[idx]));
}

static void drawMenu(Canvas &c, const Menu &m) {
  if (cur.flat) {
    c.fillRoundRect(m.r.x, m.r.y, m.r.w, m.r.h, cur.radius, cur.face);
    c.roundRect(m.r.x, m.r.y, m.r.w, m.r.h, cur.radius, cur.light);
  } else {
    c.fillRect(m.r, cur.face);
    ui::bevel(c, m.r, true);
  }
  if (m.banner) {   // vertical banner of the start menu
    Rect b(m.r.x + 3, m.r.y + 3, 28, m.r.h - 6);
    c.gradientV(b.x, b.y, b.w, b.h, cur.titleA2, cur.titleA1);
    c.icon(b.x + 2, b.bottom() - 28, ICON_LOGO, 2);
    const char *letters = "RETRODESK";
    for (int i = 0; letters[i]; i++) {
      char s[2] = {letters[i], 0};
      c.textAligned(Rect(b.x, b.y + 4 + i * 19, b.w, 19), s, font_pixel, 0xFFFF);
    }
  }
  for (size_t i = 0; i < m.items.size(); i++) {
    const MenuItem &it = m.items[i];
    Rect r = itemRect(m, i);
    if (it.id == -1) {
      ui::separator(c, r.x + 4, r.y + 4, r.w - 8);
      continue;
    }
    bool hl = (int)i == m.hover && it.enabled;
    if (hl) {
      if (cur.flat) c.fillRoundRect(r.x + 2, r.y + 1, r.w - 4, r.h - 2, 6, cur.select);
      else c.fillRect(r, cur.select);
    }
    uint16_t fg = !it.enabled ? cur.textDim : hl ? cur.selectText : cur.text;
    if (it.icon) c.icon(r.x + 6, r.y + (r.h - 24) / 2, *it.icon, 2, !it.enabled);
    else if (it.checked) ui::glyphCheck(c, r.x + 18, r.y + r.h / 2, 6, fg);
    if (!it.enabled && !cur.flat) c.textAligned(Rect(r.x + 39, r.y + 1, r.w, r.h), it.label, font_ui, cur.light, ALIGN_LEFT);
    c.textAligned(Rect(r.x + 38, r.y, r.w, r.h), it.label, font_ui, fg, ALIGN_LEFT);
    if (it.submenu >= 0) ui::glyphArrowRight(c, r.right() - 14, r.y + r.h / 2, 5, fg);
    if (it.icon && it.checked) ui::glyphCheck(c, r.right() - 18, r.y + r.h / 2, 5, fg);
  }
}

void closeMenus() {
  for (auto &m : menus) invalidate(m.r);
  menus.clear();
  if (startOpen) {
    startOpen = false;
    invalidateTaskbar();
  }
}

void popup(const std::vector<MenuItem> &items, int x, int y, std::function<void(int)> onPick) {
  closeMenus();
  Menu m;
  m.items = items;
  layoutMenu(m, x, y, false);
  menus.push_back(m);
  menuPick = onPick;
  snd::play(snd::S_MENU);
  menuSub = nullptr;
  ignoreUp = true;
  openX = input::x();
  openY = input::y();
  invalidate(m.r);
}

// Start menu: groups with submenus, then system entries
enum { CMD_ABOUT = 1000, CMD_SAVER, CMD_RESTART, CMD_THEME_RETRO, CMD_THEME_MODERN, CMD_THEME_CUSTOM, CMD_ARRANGE, CMD_MINALL, CMD_SETTINGS };

static std::vector<MenuItem> groupItems(int g) {
  std::vector<MenuItem> v;
  int n;
  const AppInfo *a = apps::list(n);
  for (int i = 0; i < n; i++)
    if (a[i].group == g) {
      MenuItem it{a[i].title, a[i].icon, i};
      it.enabled = a[i].create != nullptr;
      v.push_back(it);
    }
  return v;
}

static void pickApp(int id) {
  int n;
  const AppInfo *a = apps::list(n);
  if (id >= 0 && id < n) open(&a[id]);
  else if (id == CMD_ABOUT) openById("about");
  else if (id == CMD_SETTINGS) openById("settings");
  else if (id == CMD_RESTART) plat::restart();
  else if (id == CMD_SAVER) openById("saver");
}

static void openStart() {
  closeMenus();
  Menu m;
  m.banner = true;
  for (int g = 0; g < GROUP_HIDDEN; g++) {
    MenuItem it{apps::groupName((AppGroup)g), apps::groupIcon((AppGroup)g), 900 + g};
    it.submenu = g;
    m.items.push_back(it);
  }
  m.items.push_back(MenuItem{"", nullptr, -1});
  m.items.push_back(MenuItem{"Settings", &ICON_GEAR, CMD_SETTINGS});
  m.items.push_back(MenuItem{"About RetroDesk", &ICON_ABOUT, CMD_ABOUT});
  m.items.push_back(MenuItem{"Screen saver", &ICON_SAVER, CMD_SAVER});
  m.items.push_back(MenuItem{"Restart", &ICON_STARTUP, CMD_RESTART});
  layoutMenu(m, 2, H - TASKBAR_H, true);
  menus.push_back(m);
  menuPick = pickApp;
  menuSub = groupItems;
  startOpen = true;
  snd::play(snd::S_MENU);
  ignoreUp = true;
  openX = input::x();
  openY = input::y();
  invalidate(m.r);
  invalidateTaskbar();
}

static void desktopMenu(int x, int y) {
  std::vector<MenuItem> v;
  MenuItem a{"Retro grey", nullptr, CMD_THEME_RETRO};
  a.checked = theme::id() == THEME_RETRO;
  MenuItem b{"Dark modern", nullptr, CMD_THEME_MODERN};
  b.checked = theme::id() == THEME_MODERN;
  MenuItem c{"Custom colors", nullptr, CMD_THEME_CUSTOM};
  c.checked = theme::id() == THEME_CUSTOM;
  v.push_back(a);
  v.push_back(b);
  v.push_back(c);
  v.push_back(MenuItem{"", nullptr, -1});
  v.push_back(MenuItem{"Arrange windows", nullptr, CMD_ARRANGE});
  v.push_back(MenuItem{"Minimize all", nullptr, CMD_MINALL});
  v.push_back(MenuItem{"", nullptr, -1});
  v.push_back(MenuItem{"Settings", &ICON_GEAR, CMD_SETTINGS});
  v.push_back(MenuItem{"About RetroDesk", &ICON_ABOUT, CMD_ABOUT});
  popup(v, x, y, [](int id) {
    if (id >= CMD_THEME_RETRO && id <= CMD_THEME_CUSTOM) {
      theme::apply((ThemeId)(id - CMD_THEME_RETRO));
      plat::setInt("theme", id - CMD_THEME_RETRO);
      refreshTheme();
    } else if (id == CMD_ARRANGE) {
      Rect wa = workArea();
      int k = 0;
      for (Window *w : wins) {
        if (w->minimized) continue;
        moveWindow(w, 12 + k * 28, 10 + k * 24);
        k++;
      }
      (void)wa;
    } else if (id == CMD_MINALL) {
      for (Window *w : std::vector<Window *>(wins)) minimize(w);
    } else
      pickApp(id);
  });
}

// Which menu and item are under the pointer (-1 if none)
static bool menuHit(int x, int y, int &mi, int &ii) {
  for (int m = (int)menus.size() - 1; m >= 0; m--) {
    if (!menus[m].r.contains(x, y)) continue;
    mi = m;
    ii = -1;
    for (size_t i = 0; i < menus[m].items.size(); i++)
      if (itemRect(menus[m], i).contains(x, y) && menus[m].items[i].id != -1) ii = i;
    return true;
  }
  return false;
}

static void menuHover(int x, int y) {
  int mi, ii;
  if (!menuHit(x, y, mi, ii)) return;
  Menu &m = menus[mi];
  if (m.hover == ii) return;
  m.hover = ii;
  invalidate(m.r);
  // Close deeper menus, open a submenu if needed
  while ((int)menus.size() > mi + 1) {
    invalidate(menus.back().r);
    menus.pop_back();
  }
  if (ii >= 0 && m.items[ii].submenu >= 0 && menuSub) {
    Menu sub;
    sub.items = menuSub(m.items[ii].submenu);
    if (sub.items.empty()) {
      MenuItem e{"(empty)", nullptr, 0};
      e.enabled = false;
      sub.items.push_back(e);
    }
    Rect ir = itemRect(m, ii);
    layoutMenu(sub, m.r.right() - 4, ir.y - 3, false);
    menus.push_back(sub);
    invalidate(sub.r);
  }
}

// ------------------------------------------------------------------------------------------
// Message box (a tiny built-in app)
class MessageBox : public App {
 public:
  char text[200];
  bool down = false;
  Rect ok() const { return Rect(clientW() / 2 - 50, clientH() - 44, 100, 32); }
  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    c.icon(14, 16, ICON_ABOUT, 3);
    c.textWrap(Rect(64, 18, s.w - 78, s.h - 70), text, font_ui, cur.text);
    ui::button(c, ok(), "OK", down, true, true);
  }
  void onMouse(const InputEvent &e, int x, int y) override {
    bool in = ok().contains(x, y);
    if (e.type == EV_DOWN && in) down = true;
    else if (e.type == EV_UP) {
      bool fire = down && in;
      down = false;
      invalidate(ok());
      if (fire) {
        close();
        return;
      }
    }
    invalidate(ok());
  }
};
static App *makeMessage() { return new MessageBox(); }
static const AppInfo MSG_INFO = {"msg", "Message", GROUP_HIDDEN, &ICON_ABOUT, makeMessage, 360, 150, false, false};

void message(const char *title, const char *text) {
  Window *w = open(&MSG_INFO);
  if (!w) return;
  snd::play(snd::S_NOTIFY);
  strncpy(w->title, title, sizeof(w->title) - 1);
  MessageBox *mb = (MessageBox *)w->app;
  strncpy(mb->text, text, sizeof(mb->text) - 1);
  mb->text[sizeof(mb->text) - 1] = 0;
}

// ------------------------------------------------------------------------------------------
// Input routing
static Window *windowAt(int x, int y) {
  for (int i = (int)wins.size() - 1; i >= 0; i--)
    if (!wins[i]->minimized && wins[i]->frame.contains(x, y)) return wins[i];
  return nullptr;
}

static void toApp(Window *w, const InputEvent &e) {
  Rect c = w->client();
  w->app->onMouse(e, e.x - c.x, e.y - c.y);
}

static void stopSaver() {
  saverOn = false;
  screen::showCursor(true);
  invalidateAll();
}

void startSaver(int kind) {
  closeMenus();
  saverKind = kind;
  saver::start(kind, W, H);
  saverOn = true;
  saverFrame = 0;
  saverStart = plat::millis();
  screen::showCursor(false);
  invalidateAll();
}

static std::function<void(const InputEvent &)> excl;
static std::function<void(Canvas &)> exclDraw;
void beginExclusive(std::function<void(const InputEvent &)> onInput, std::function<void(Canvas &)> draw) {
  closeMenus();
  excl = onInput;
  exclDraw = draw;
  screen::showCursor(false);
  dirty.clear();
  if (exclDraw) invalidateAll();
}
void endExclusive() {
  if (!excl) return;
  excl = nullptr;
  exclDraw = nullptr;
  screen::showCursor(true);
  invalidateAll();
}
bool exclusive() { return (bool)excl; }

void handle(const InputEvent &e) {
  if (excl) {
    auto f = excl;   // the callback may end exclusive mode
    f(e);
    return;
  }
  if (saverOn) {   // any input wakes up the desktop; the event itself is swallowed
    if (plat::millis() - saverStart > 800) stopSaver();   // short grace period after a preview click
    return;
  }
  screen::moveCursor(e.x, e.y);

  // Middle button = "back": close the active window (or the open menu)
  if (e.type == EV_DOWN && e.button == BTN_MIDDLE) {
    if (!menus.empty()) closeMenus();
    else if (Window *a = active()) {
      if (!a->app->onBack()) close(a);
    }
    return;
  }

  // 1. Window drag in progress
  if (dragWin) {
    if (e.type == EV_MOVE) {
      if (outlineDrag) {   // only the dotted outline follows the mouse
        Rect wa = workArea();
        int x = std::max(-dragWin->frame.w + 80, std::min(e.x - dragDX, wa.w - 80));
        int y = std::max(0, std::min(e.y - dragDY, wa.h - TITLE_H));
        dragRect = Rect(x, y, dragWin->frame.w, dragWin->frame.h);
        screen::setOutline(dragRect);
      } else
        moveWindow(dragWin, e.x - dragDX, e.y - dragDY);
    }
    if (e.type == EV_UP && e.button == BTN_LEFT) {
      if (outlineDrag) {
        screen::setOutline(Rect());
        if (!dragRect.empty()) moveWindow(dragWin, dragRect.x, dragRect.y);
      }
      dragWin = nullptr;
      screen::setCursor(CURSOR_ARROW);
    }
    return;
  }
  // 2. Title bar button held
  if (btnWin) {
    bool in = titleBtn(btnWin, btnKind).contains(e.x, e.y);
    if (in != btnInside) {
      btnInside = in;
      invalidate(titleBtn(btnWin, btnKind));
    }
    if (e.type == EV_UP) {
      Window *w = btnWin;
      int k = btnKind;
      btnWin = nullptr;
      invalidate(titleBtn(w, k));
      if (in) {
        if (k == 1) close(w);
        else minimize(w);
      }
    }
    return;
  }
  // 3. Mouse captured by an app
  if (captureWin) {
    Window *w = captureWin;
    if (e.type == EV_UP && !(e.buttons & (BTN_LEFT | BTN_RIGHT))) captureWin = nullptr;
    toApp(w, e);
    return;
  }
  // 4. Menus
  if (!menus.empty()) {
    int mi, ii;
    bool hit = menuHit(e.x, e.y, mi, ii);
    if (e.type == EV_MOVE) {
      if (hit) menuHover(e.x, e.y);
      return;
    }
    if (e.type == EV_DOWN && !hit) {
      bool onStart = startBtnRect().contains(e.x, e.y);
      closeMenus();
      if (onStart) return;   // clicking Start again just closes the menu
      // fall through: the click also reaches what is under the pointer
    } else if (e.type == EV_DOWN && hit) {
      menuHover(e.x, e.y);
      return;
    } else if (e.type == EV_UP && ignoreUp && abs(e.x - openX) < 6 && abs(e.y - openY) < 6) {
      ignoreUp = false;
      return;
    } else if (e.type == EV_UP && hit) {
      ignoreUp = false;
      if (ii >= 0) {
        const MenuItem &it = menus[mi].items[ii];
        if (it.enabled && it.submenu < 0) {
          int id = it.id;
          auto pick = menuPick;
          closeMenus();
          if (pick) pick(id);
        }
      }
      return;
    } else
      return;
  }

  // 5. Taskbar
  if (taskbarRect().contains(e.x, e.y) || pressedTask >= 0 || startPressed) {
    std::vector<Rect> tbtn = taskButtons();
    if (e.type == EV_DOWN && e.button == BTN_LEFT) {
      if (startBtnRect().contains(e.x, e.y)) {
        openStart();
        return;
      }
      for (size_t i = 0; i < tbtn.size(); i++)
        if (tbtn[i].contains(e.x, e.y)) {
          pressedTask = i;
          invalidateTaskbar();
        }
      return;
    }
    if (e.type == EV_DOWN && e.button == BTN_RIGHT) {
      for (size_t i = 0; i < tbtn.size(); i++)
        if (tbtn[i].contains(e.x, e.y)) {
          Window *w = wins[i];
          std::vector<MenuItem> v = {{"Restore", nullptr, 1}, {"Minimize", nullptr, 2}, {"", nullptr, -1}, {"Close", nullptr, 3}};
          v[0].enabled = w->minimized || w != active();
          v[1].enabled = !w->minimized;
          int wid = w->id;
          popup(v, e.x - 20, tbtn[i].y - 4 - (3 * MENU_ITEM_H + 16), [wid](int id) {
            for (Window *x : wins)
              if (x->id == wid) {
                if (id == 1) focus(x);
                else if (id == 2) minimize(x);
                else if (id == 3) close(x);
                return;
              }
          });
          return;
        }
    }
    if (e.type == EV_UP && pressedTask >= 0) {
      int i = pressedTask;
      pressedTask = -1;
      if (i < (int)tbtn.size() && tbtn[i].contains(e.x, e.y)) {
        Window *w = wins[i];
        if (w == active()) minimize(w);
        else focus(w);
      }
      invalidateTaskbar();
    }
    return;
  }

  // 6. Windows
  if (Window *w = windowAt(e.x, e.y)) {
    if (e.type == EV_DOWN) {
      if (w != active()) focus(w);
      if (deskSel >= 0) {
        invalidate(deskIcons[deskSel].r);
        deskSel = -1;
      }
      if (e.button == BTN_LEFT) {
        for (int k = 1; k <= 2; k++)
          if (titleBtn(w, k).contains(e.x, e.y)) {
            btnWin = w;
            btnKind = k;
            btnInside = true;
            invalidate(titleBtn(w, k));
            return;
          }
        Rect title(w->frame.x, w->frame.y, w->frame.w, BORDER + TITLE_H);
        if (title.contains(e.x, e.y)) {
          dragWin = w;
          dragRect = Rect();
          dragDX = e.x - w->frame.x;
          dragDY = e.y - w->frame.y;
          screen::setCursor(CURSOR_MOVE);
          return;
        }
      }
      if (w->client().contains(e.x, e.y)) {
        captureWin = w;
        toApp(w, e);
      }
      return;
    }
    if (w->client().contains(e.x, e.y)) toApp(w, e);   // hover moves and wheel
    return;
  }

  // 7. Desktop
  if (e.type == EV_DOWN) {
    int hit = -1;
    for (size_t i = 0; i < deskIcons.size(); i++)
      if (deskIcons[i].r.contains(e.x, e.y)) hit = i;
    if (hit != deskSel) {
      if (deskSel >= 0) invalidate(deskIcons[deskSel].r);
      deskSel = hit;
      if (hit >= 0) invalidate(deskIcons[hit].r);
    }
    if (e.button == BTN_LEFT) {
      uint32_t now = plat::millis();
      bool dbl = now - lastClickT < 450 && abs(e.x - lastClickX) < 10 && abs(e.y - lastClickY) < 10;
      lastClickT = dbl ? 0 : now;
      lastClickX = e.x;
      lastClickY = e.y;
      // Double click (or a tap on the touch screen) opens the app
      if (hit >= 0 && (dbl || e.touch)) open(deskIcons[hit].app);
    } else if (e.button == BTN_RIGHT && hit < 0)
      desktopMenu(e.x, e.y);
  }
}

// ------------------------------------------------------------------------------------------
void tick(uint32_t now) {
  if (saverOn) {
    if (now - saverFrame >= 50) {   // ~20 frames per second
      saverFrame = now;
      saver::step(now);
      invalidateAll();
    }
    return;
  }
  if (saverIdle > 0 && now - input::lastActivity() > (uint32_t)saverIdle * 60000u && !dragWin && !excl) startSaver(saverKind);
  for (Window *w : std::vector<Window *>(wins)) {
    uint16_t iv = w->app->tickInterval();
    if (iv && now - w->lastTick >= iv) {
      w->lastTick = now;
      w->app->onTick(now);
    }
  }
  // Tray: redraw when the minute, battery or mouse state changes
  struct tm t;
  int m = plat::localTime(&t) ? t.tm_hour * 60 + t.tm_min : -1;
  int b = plat::batteryPct();
  input::MouseState ms = input::mouseState();
  static uint32_t lastBlink = 0;
  static int lastWifi = -1;
  int wifiNow = net::state() * 1000 + (net::state() == net::CONNECTED ? (net::rssi() >= -55 ? 4 : net::rssi() >= -65 ? 3 : net::rssi() >= -75 ? 2 : 1) : 0);
  if (wifiNow != lastWifi) {
    if (lastWifi >= 0 && lastWifi / 1000 != net::CONNECTED && net::state() == net::CONNECTED) snd::play(snd::S_NOTIFY);
    lastWifi = wifiNow;
    invalidate(trayRect());
  }
  bool blink = (ms == input::MOUSE_SEARCHING || net::state() == net::CONNECTING) && now - lastBlink > 600;
  if (blink) lastBlink = now;
  if (m != lastMin || b != lastBat || ms != lastMouse || blink) {
    lastMin = m;
    lastBat = b;
    lastMouse = ms;
    invalidate(trayRect());
  }
}

// The scene: everything inside the canvas clip, bottom to top
static void drawScene(Canvas &c) {
  if (exclDraw) {   // a full screen view
    exclDraw(c);
    return;
  }
  if (saverOn) {
    saver::draw(c);
    return;
  }
  Rect d = c.clip();
  Window *act = active();
  drawDesktop(c);
  for (Window *w : wins) {
    if (w->minimized || !w->frame.overlaps(d)) continue;
    drawFrame(c, w, w == act);
    Rect cl = w->client();
    Rect area = cl.intersect(d);
    if (!area.empty()) {
      c.setClip(area);
      c.setOrigin(cl.x, cl.y);
      w->app->onDraw(c, Rect(0, 0, cl.w, cl.h));
      c.setOrigin(0, 0);
      c.setClip(d);
    }
  }
  if (taskbarRect().overlaps(d)) drawTaskbar(c);
  for (auto &m : menus)
    if (m.r.overlaps(d)) drawMenu(c, m);
}

void render() {
  if (excl && !exclDraw) {   // the screen belongs to a full screen app that draws by itself
    dirty.clear();
    return;
  }
  if (dirty.empty()) return;
  std::vector<Rect> list;
  list.swap(dirty);
  for (const Rect &d : list) screen::paint(d);
  display::sync();   // nothing left on the bus: apps may use the SD card right after (C6: same bus)
}

void setScreenSaver(int idleMinutes, int kind) {
  saverIdle = idleMinutes;
  saverKind = kind;
}

void refreshTheme() {
  layoutDesktop();
  invalidateAll();
}

void begin(int cornerInset, bool dragOutline) {
  W = screen::width();
  H = screen::height();
  inset = cornerInset;
  outlineDrag = dragOutline;
  screen::setScene(drawScene);
  layoutDesktop();
  invalidateAll();
}

}  // namespace wm
