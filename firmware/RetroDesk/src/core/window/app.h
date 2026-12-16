// RetroDesk – application interface.
// An app is a class derived from App. The window manager owns the window and calls the
// virtual functions below. All coordinates given to an app are relative to its client area.
#pragma once
#include "../gfx/canvas.h"
#include "../input/input.h"
#include "../ui/theme.h"
#include "../ui/icons.h"

struct Window;

enum AppGroup : uint8_t { GROUP_GAMES, GROUP_UTILITIES, GROUP_MEDIA, GROUP_SYSTEM, GROUP_HIDDEN, GROUP_COUNT };

class App {
 public:
  virtual ~App() {}
  virtual void onOpen() {}
  // Draw the client area. The canvas origin is the client's top-left corner and the canvas is
  // clipped to the part that needs redrawing. size = Rect(0, 0, clientW, clientH).
  virtual void onDraw(Canvas &c, const Rect &size) = 0;
  // Mouse inside the client area (x, y relative). Also called for UP/MOVE after a DOWN that
  // started in this window, even when the pointer has left it (mouse capture).
  virtual void onMouse(const InputEvent &e, int x, int y) {}
  // Periodic tick for animations / games. Return the wanted interval in ms (0 = no ticks).
  virtual uint16_t tickInterval() { return 0; }
  virtual void onTick(uint32_t now) {}
  // Return false to keep the window open (e.g. "save changes?")
  virtual bool onClose() { return true; }
  virtual void onFocus(bool focused) {}
  // Middle mouse button = "back". Return true if the app handled it (e.g. folder up);
  // otherwise the window is closed.
  virtual bool onBack() { return false; }

  void invalidate();                  // redraw the whole client area
  void invalidate(const Rect &r);     // redraw a part (client coordinates)
  int clientW() const;
  int clientH() const;
  void setTitle(const char *t);
  void close();

  Window *win = nullptr;
};

struct AppInfo {
  const char *id;          // short id, also used for "startup apps"
  const char *title;
  AppGroup group;
  const Icon *icon;
  App *(*create)();        // nullptr = not implemented yet (shown greyed out)
  int16_t w, h;            // client size (0 = default)
  bool single;             // only one instance
  bool resizable;
};

namespace apps {
const AppInfo *list(int &count);
const AppInfo *find(const char *id);
const char *groupName(AppGroup g);
const Icon *groupIcon(AppGroup g);
}  // namespace apps

// Small immediate-mode helpers for apps: remember which button is pressed
struct ButtonTracker {
  int pressed = -1;    // index of the button under a held mouse button
  int hit(const Rect *rects, int n, int x, int y) const {
    for (int i = 0; i < n; i++)
      if (rects[i].contains(x, y)) return i;
    return -1;
  }
};
