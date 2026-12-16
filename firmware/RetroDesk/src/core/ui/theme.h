// RetroDesk – themes and the shared look of frames, buttons and fields
#pragma once
#include "../gfx/canvas.h"

enum ThemeId : uint8_t { THEME_RETRO = 0, THEME_MODERN = 1, THEME_CUSTOM = 2, THEME_COUNT };

struct Theme {
  const char *name;
  bool flat;            // false = 3D bevels (retro), true = flat with rounded corners (modern)
  uint8_t radius;       // corner radius for windows/buttons in flat mode
  uint16_t desktop, desktop2;   // desktop background (two colors: gradient or pattern)
  bool desktopPattern;          // true = dither the two colors, false = vertical gradient
  uint16_t face, light, shadow, dark;   // window/button face and bevel colors
  uint16_t text, textDim, textInv;
  uint16_t field;               // text field / list background
  uint16_t titleA1, titleA2;    // active title bar gradient
  uint16_t titleI1, titleI2;    // inactive title bar gradient
  uint16_t titleText, titleTextI;
  uint16_t select, selectText;  // menu / list highlight
  uint16_t taskbar;
  uint16_t accent;
  const Font *titleFont;
};

namespace theme {
extern Theme cur;                         // the active theme (copied from a preset)
void apply(ThemeId id);
ThemeId id();
// Custom theme: change the base colors (derived colors are computed)
void setCustom(uint16_t desktop, uint16_t face, uint16_t accent, uint16_t title);
uint16_t lighten(uint16_t c, uint8_t amount);
uint16_t darken(uint16_t c, uint8_t amount);
}  // namespace theme

// Metrics shared by the window manager and apps
namespace metrics {
constexpr int TITLE_H = 28;      // title bar height
constexpr int BORDER = 3;        // window frame width
constexpr int TASKBAR_H = 36;
constexpr int MENU_ITEM_H = 32;
constexpr int TITLE_BTN = 22;    // size of title bar buttons
}

// Drawing helpers that follow the current theme
namespace ui {
void bevel(Canvas &c, const Rect &r, bool raised, bool thick = true);   // 3D frame (retro) or border (modern)
void panel(Canvas &c, const Rect &r, bool raised = true);                // filled face + bevel
void field(Canvas &c, const Rect &r);                                     // sunken white field
void button(Canvas &c, const Rect &r, const char *label, bool pressed, bool enabled = true, bool def = false);
void iconButton(Canvas &c, const Rect &r, const Icon &ic, bool pressed, bool enabled = true);
void glyphClose(Canvas &c, int cx, int cy, int s, uint16_t col);
void glyphMinimize(Canvas &c, int cx, int cy, int s, uint16_t col);
void glyphArrowRight(Canvas &c, int cx, int cy, int s, uint16_t col);
void glyphCheck(Canvas &c, int cx, int cy, int s, uint16_t col);
void separator(Canvas &c, int x, int y, int w);
void progress(Canvas &c, const Rect &r, int pct, uint16_t col);
void slider(Canvas &c, const Rect &r, int value, int minV, int maxV);            // horizontal slider
int sliderValue(const Rect &r, int x, int minV, int maxV);                       // value for a pointer x
void radio(Canvas &c, int x, int y, const char *label, bool on);                 // y = top of the line
void checkbox(Canvas &c, int x, int y, const char *label, bool on);
void groupBox(Canvas &c, const Rect &r, const char *title);
}  // namespace ui
