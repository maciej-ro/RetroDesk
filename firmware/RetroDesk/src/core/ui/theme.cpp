// RetroDesk – theme presets and themed drawing helpers
#include "theme.h"

namespace theme {

static const Theme RETRO = {
    "Retro grey", false, 0,
    hex565(0x008080), hex565(0x006A6A), false,
    hex565(0xC0C0C0), hex565(0xFFFFFF), hex565(0x808080), hex565(0x000000),
    hex565(0x000000), hex565(0x808080), hex565(0xFFFFFF),
    hex565(0xFFFFFF),
    hex565(0x000080), hex565(0x1084D0),
    hex565(0x808080), hex565(0xB5B5B5),
    hex565(0xFFFFFF), hex565(0xD4D0C8),
    hex565(0x000080), hex565(0xFFFFFF),
    hex565(0xC0C0C0),
    hex565(0x000080),
    &font_ui_b};

static const Theme MODERN = {
    "Dark modern", true, 8,
    hex565(0x1B2033), hex565(0x0B0E18), false,
    hex565(0x232838), hex565(0x343B52), hex565(0x161A27), hex565(0x0E111A),
    hex565(0xE8ECF5), hex565(0x8A93AB), hex565(0x0B0E18),
    hex565(0x161A27),
    hex565(0x2B3250), hex565(0x2B3250),
    hex565(0x1D2131), hex565(0x1D2131),
    hex565(0xFFFFFF), hex565(0x8A93AB),
    hex565(0x4C8DFF), hex565(0xFFFFFF),
    hex565(0x12151F),
    hex565(0x4C8DFF),
    &font_ui_b};

Theme cur = RETRO;
static ThemeId curId = THEME_RETRO;
static Theme custom = RETRO;

uint16_t lighten(uint16_t c, uint8_t a) { return blend565(c, 0xFFFF, a); }
uint16_t darken(uint16_t c, uint8_t a) { return blend565(c, 0x0000, a); }

void setCustom(uint16_t desktop, uint16_t face, uint16_t accent, uint16_t title) {
  custom = RETRO;
  custom.name = "Custom";
  custom.desktop = desktop;
  custom.desktop2 = darken(desktop, 60);
  custom.face = face;
  custom.light = lighten(face, 150);
  custom.shadow = darken(face, 90);
  custom.dark = darken(face, 200);
  custom.taskbar = face;
  custom.titleA1 = title;
  custom.titleA2 = lighten(title, 90);
  custom.select = accent;
  custom.accent = accent;
  // Pick black or white text depending on the face brightness
  uint8_t r = (face >> 11) << 3, g = ((face >> 5) & 63) << 2, b = (face & 31) << 3;
  bool darkFace = (r * 3 + g * 6 + b) / 10 < 110;
  custom.text = darkFace ? hex565(0xF0F0F0) : 0;
  custom.field = darkFace ? darken(face, 80) : 0xFFFF;
  if (curId == THEME_CUSTOM) cur = custom;
}

void apply(ThemeId id) {
  curId = id;
  cur = id == THEME_MODERN ? MODERN : id == THEME_CUSTOM ? custom : RETRO;
}
ThemeId id() { return curId; }

}  // namespace theme

namespace ui {
using theme::cur;

void bevel(Canvas &c, const Rect &r, bool raised, bool thick) {
  if (cur.flat) {
    c.roundRect(r.x, r.y, r.w, r.h, cur.radius > 4 ? 6 : cur.radius, raised ? cur.light : cur.dark);
    return;
  }
  uint16_t tl = raised ? cur.light : cur.shadow, br = raised ? cur.dark : cur.light;
  c.hline(r.x, r.y, r.w - 1, tl);
  c.vline(r.x, r.y, r.h - 1, tl);
  c.hline(r.x, r.bottom() - 1, r.w, br);
  c.vline(r.right() - 1, r.y, r.h, br);
  if (thick) {   // inner line for the classic double bevel
    uint16_t tl2 = raised ? cur.face : cur.dark, br2 = raised ? cur.shadow : cur.face;
    c.hline(r.x + 1, r.y + 1, r.w - 3, tl2);
    c.vline(r.x + 1, r.y + 1, r.h - 3, tl2);
    c.hline(r.x + 1, r.bottom() - 2, r.w - 2, br2);
    c.vline(r.right() - 2, r.y + 1, r.h - 2, br2);
  }
}

void panel(Canvas &c, const Rect &r, bool raised) {
  if (cur.flat) {
    c.fillRoundRect(r.x, r.y, r.w, r.h, 6, raised ? cur.light : cur.shadow);
    return;
  }
  c.fillRect(r, cur.face);
  bevel(c, r, raised);
}

void field(Canvas &c, const Rect &r) {
  if (cur.flat) {
    c.fillRoundRect(r.x, r.y, r.w, r.h, 6, cur.field);
    c.roundRect(r.x, r.y, r.w, r.h, 6, cur.light);
    return;
  }
  c.fillRect(r, cur.field);
  bevel(c, r, false);
}

void button(Canvas &c, const Rect &r, const char *label, bool pressed, bool enabled, bool def) {
  if (cur.flat) {
    uint16_t bg = def ? cur.accent : pressed ? cur.shadow : cur.light;
    c.fillRoundRect(r.x, r.y, r.w, r.h, cur.radius, bg);
    uint16_t fg = !enabled ? cur.textDim : def ? 0xFFFF : cur.text;
    c.textAligned(Rect(r.x, r.y + (pressed ? 1 : 0), r.w, r.h), label, font_ui, fg);
    return;
  }
  c.fillRect(r, cur.face);
  if (def && !pressed) c.rect(r, cur.dark);
  Rect b = def ? r.inset(1) : r;
  bevel(c, b, !pressed);
  int d = pressed ? 1 : 0;
  Rect t(r.x + d, r.y + d, r.w, r.h);
  if (!enabled) c.textAligned(Rect(t.x + 1, t.y + 1, t.w, t.h), label, font_ui, cur.light);
  c.textAligned(t, label, font_ui, enabled ? cur.text : cur.shadow);
}

void iconButton(Canvas &c, const Rect &r, const Icon &ic, bool pressed, bool enabled) {
  button(c, r, "", pressed, enabled);
  int s = (r.h - 8) / ic.h;
  if (s < 1) s = 1;
  int d = pressed ? 1 : 0;
  c.icon(r.x + (r.w - ic.w * s) / 2 + d, r.y + (r.h - ic.h * s) / 2 + d, ic, s, !enabled);
}

void glyphClose(Canvas &c, int cx, int cy, int s, uint16_t col) {
  for (int k = -1; k <= 0; k++) {
    c.line(cx - s + k + 1, cy - s, cx + s + k, cy + s - 1, col);
    c.line(cx + s + k, cy - s, cx - s + k + 1, cy + s - 1, col);
  }
}
void glyphMinimize(Canvas &c, int cx, int cy, int s, uint16_t col) { c.fillRect(cx - s, cy + s - 2, 2 * s - 1, 2, col); }
void glyphArrowRight(Canvas &c, int cx, int cy, int s, uint16_t col) {
  for (int i = 0; i < s; i++) c.vline(cx - s / 2 + i, cy - (s - i) + 1, 2 * (s - i) - 1, col);
}
void glyphCheck(Canvas &c, int cx, int cy, int s, uint16_t col) {
  c.thickLine(cx - s, cy, cx - s / 3, cy + s * 2 / 3, 2, col);
  c.thickLine(cx - s / 3, cy + s * 2 / 3, cx + s, cy - s * 2 / 3, 2, col);
}
void separator(Canvas &c, int x, int y, int w) {
  c.hline(x, y, w, cur.shadow);
  if (!cur.flat) c.hline(x, y + 1, w, cur.light);
}
void progress(Canvas &c, const Rect &r, int pct, uint16_t col) {
  field(c, r);
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  Rect in = r.inset(3);
  int w = in.w * pct / 100;
  if (cur.flat) c.fillRoundRect(in.x, in.y, w, in.h, 4, col);
  else
    for (int x = 0; x + 8 <= w; x += 10) c.fillRect(in.x + x, in.y, 8, in.h, col);   // classic blocks
}

void slider(Canvas &c, const Rect &r, int value, int minV, int maxV) {
  int cy = r.y + r.h / 2;
  Rect track(r.x + 8, cy - 3, r.w - 16, 6);
  if (cur.flat) c.fillRoundRect(track.x, track.y, track.w, track.h, 3, cur.shadow);
  else {
    c.fillRect(track, cur.field);
    bevel(c, track, false, false);
  }
  int pos = r.x + 8 + (value - minV) * (r.w - 16) / (maxV > minV ? maxV - minV : 1);
  if (cur.flat) {
    c.fillRoundRect(track.x, track.y, pos - track.x, track.h, 3, cur.accent);
    c.fillCircle(pos, cy, 9, 0xFFFF);
  } else {
    Rect k(pos - 6, r.y + 2, 12, r.h - 4);
    c.fillRect(k, cur.face);
    bevel(c, k, true);
  }
}

int sliderValue(const Rect &r, int x, int minV, int maxV) {
  int v = minV + (x - r.x - 8) * (maxV - minV) / (r.w - 16 > 0 ? r.w - 16 : 1);
  return v < minV ? minV : v > maxV ? maxV : v;
}

void radio(Canvas &c, int x, int y, const char *label, bool on) {
  int cy = y + font_ui.lineH / 2;
  c.fillCircle(x + 8, cy, 8, cur.field);
  c.circle(x + 8, cy, 8, cur.flat ? cur.light : cur.shadow);
  if (on) c.fillCircle(x + 8, cy, 4, cur.flat ? cur.accent : cur.text);
  c.text(x + 24, y, label, font_ui, cur.text);
}

void checkbox(Canvas &c, int x, int y, const char *label, bool on) {
  Rect b(x, y + (font_ui.lineH - 16) / 2, 16, 16);
  field(c, b);
  if (on) glyphCheck(c, b.x + 8, b.y + 8, 5, cur.flat ? cur.accent : cur.text);
  c.text(x + 24, y, label, font_ui, cur.text);
}

void groupBox(Canvas &c, const Rect &r, const char *title) {
  int ty = r.y + font_ui.lineH / 2;
  if (cur.flat) c.roundRect(r.x, ty, r.w, r.h - (ty - r.y), 6, cur.light);
  else {
    c.rect(r.x, ty, r.w, r.h - (ty - r.y), cur.shadow);
    c.rect(r.x + 1, ty + 1, r.w - 2, r.h - (ty - r.y) - 2, cur.light);
  }
  int tw = Canvas::textWidth(title, font_ui);
  c.fillRect(r.x + 8, r.y, tw + 8, font_ui.lineH, cur.face);
  c.text(r.x + 12, r.y, title, font_ui, cur.flat ? cur.textDim : cur.text);
}

}  // namespace ui
