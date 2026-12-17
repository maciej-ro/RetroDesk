// RetroDesk – a scrolling list for apps: rows, scrollbar, mouse wheel and touch drag.
// The app owns the data; ListView only knows the number of rows and draws them through a callback.
#pragma once
#include "../window/app.h"

struct ListView {
  Rect r;              // where the list is (client coordinates)
  int rowH = 30;
  int count = 0;
  int scroll = 0;      // first visible row
  int sel = -1;        // highlighted row

  int visible() const { return (r.h - 4) / rowH; }
  int maxScroll() const { return count > visible() ? count - visible() : 0; }
  bool hasBar() const { return maxScroll() > 0; }
  Rect bar() const { return Rect(r.right() - 16, r.y + 2, 14, r.h - 4); }
  Rect thumb() const {
    Rect sb = bar();
    if (!hasBar()) return Rect();
    int th = sb.h * visible() / count;
    if (th < 24) th = 24;
    return Rect(sb.x, sb.y + (sb.h - th) * scroll / maxScroll(), sb.w, th);
  }
  Rect rowRect(int i) const { return Rect(r.x + 2, r.y + 2 + (i - scroll) * rowH, r.w - (hasBar() ? 20 : 4), rowH); }
  void clamp() { scroll = scroll < 0 ? 0 : scroll > maxScroll() ? maxScroll() : scroll; }
  void ensureVisible(int i) {
    if (i < 0) return;
    if (i < scroll) scroll = i;
    else if (i >= scroll + visible()) scroll = i - visible() + 1;
    clamp();
  }

  // drawRow(canvas, rowRect, index, highlighted)
  template <class F>
  void draw(Canvas &c, F drawRow) {
    ui::field(c, r);
    Rect old = c.clip();
    c.setClip(old.intersect(Rect(c.originX() + r.x + 2, c.originY() + r.y + 2, r.w - 4, r.h - 4)));
    for (int i = scroll; i < count && i <= scroll + visible(); i++) {
      Rect rr = rowRect(i);
      bool hl = i == sel;
      if (hl) {
        if (theme::cur.flat) c.fillRoundRect(rr.x, rr.y, rr.w, rr.h, 6, theme::cur.select);
        else c.fillRect(rr, theme::cur.select);
      }
      drawRow(c, rr, i, hl);
    }
    c.setClip(old);
    if (hasBar()) {
      Rect sb = bar();
      c.fillRect(sb, theme::cur.flat ? theme::cur.shadow : theme::cur.light);
      Rect th = thumb();
      if (theme::cur.flat) c.fillRoundRect(th.x + 2, th.y, th.w - 4, th.h, 5, theme::cur.light);
      else ui::panel(c, th);
    }
  }

  // Returns the row that was tapped / clicked (on release, not after a drag), else -1.
  // `redraw` is set when the list needs to be drawn again.
  int mouse(const InputEvent &e, int x, int y, bool &redraw) {
    if (e.type == EV_WHEEL && r.contains(x, y)) {
      int ns = scroll - e.wheel * 3;
      scroll = ns;
      clamp();
      redraw = true;
      return -1;
    }
    if (e.type == EV_DOWN && e.button == BTN_LEFT && r.contains(x, y)) {
      if (hasBar() && bar().contains(x, y)) {
        Rect th = thumb();
        mode = THUMB;
        dragOff = th.contains(x, y) ? y - th.y : th.h / 2;
      } else {
        mode = PRESS;
        downY = y;
        downScroll = scroll;
        downRow = scroll + (y - r.y - 2) / rowH;
        if (downRow >= count) downRow = -1;
      }
    }
    if (mode == THUMB && (e.type == EV_MOVE || e.type == EV_DOWN || e.type == EV_UP)) {
      Rect sb = bar(), th = thumb();
      int span = sb.h - th.h;
      int ns = span > 0 ? (y - dragOff - sb.y) * maxScroll() / span : 0;
      if (ns != scroll) scroll = ns, clamp(), redraw = true;
      if (e.type == EV_UP) mode = NONE;
      return -1;
    }
    if ((mode == PRESS || mode == DRAG) && e.type == EV_MOVE) {
      if (mode == PRESS && (y - downY > 10 || downY - y > 10)) mode = DRAG;
      if (mode == DRAG) {
        int ns = downScroll - (y - downY) / rowH;
        if (ns != scroll) scroll = ns, clamp(), redraw = true;
      }
      return -1;
    }
    if (e.type == EV_UP && mode != NONE) {
      bool tap = mode == PRESS;
      mode = NONE;
      if (tap && downRow >= 0 && r.contains(x, y)) return downRow;
    }
    return -1;
  }
  bool busy() const { return mode != NONE; }

 private:
  enum Mode : uint8_t { NONE, PRESS, DRAG, THUMB } mode = NONE;
  int downY = 0, downScroll = 0, downRow = -1, dragOff = 0;
};
