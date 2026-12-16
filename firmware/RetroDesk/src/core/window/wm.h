// RetroDesk – window manager: windows, desktop, taskbar, start menu, popup menus.
#pragma once
#include "app.h"
#include <functional>
#include <vector>

struct Window {
  int id;
  Rect frame;              // outer rectangle in screen coordinates
  char title[40];
  const Icon *icon;
  App *app;
  const AppInfo *info;
  bool minimized = false;
  uint32_t lastTick = 0;
  Rect client() const;     // client area in screen coordinates
};

// One entry of a popup menu
struct MenuItem {
  const char *label;
  const Icon *icon;
  int id;                  // passed to the callback; -1 = separator
  bool enabled = true;
  bool checked = false;
  int submenu = -1;        // index into the submenu table of the owner (start menu groups)
};

namespace wm {
void begin(int cornerInset = 0, bool dragOutline = false);   // inset: rounded display corners
// Apps
Window *open(const AppInfo *info);
Window *openById(const char *id);
void close(Window *w);
void minimize(Window *w);
void focus(Window *w);
Window *active();
Window *findWindow(int id);               // nullptr if that window was closed
const std::vector<Window *> &windows();
// Drawing
void invalidate(const Rect &r);          // screen coordinates
void invalidateAll();
void invalidateWindow(Window *w);
void invalidateClient(Window *w, const Rect &r);   // client coordinates
// Main loop
void handle(const InputEvent &e);
void tick(uint32_t now);
void render();
// Popup menus. The callback receives the chosen item id.
void popup(const std::vector<MenuItem> &items, int x, int y, std::function<void(int)> onPick);
void closeMenus();
// A simple message box
void message(const char *title, const char *text);
// Screen saver: start now (preview) and the idle time (0 = never)
void startSaver(int kind);
void setScreenSaver(int idleMinutes, int kind);
void refreshTheme();                      // after theme::apply()
Rect workArea();                          // screen minus the taskbar
// Hand the whole screen to an app (a full screen photo): the desktop is not drawn and every input
// event goes to onInput until endExclusive(), which redraws the desktop.
// With `draw`, the window manager keeps drawing, but the whole screen comes from `draw` (a full
// screen view built from canvas calls, e.g. a clock); use invalidate()/invalidateAll() to repaint.
// Without it, the app pushes pixels to the display itself.
void beginExclusive(std::function<void(const InputEvent &)> onInput, std::function<void(Canvas &)> draw = nullptr);
void endExclusive();
bool exclusive();
}  // namespace wm
