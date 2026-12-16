// RetroDesk – Text Edit: a small editor for text files on the SD card.
// Typing with the on-screen keyboard (button "Keys" hides it), click to place the cursor,
// wheel or finger to scroll. New / Open / Save; asks to save changes when closing.
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/window/dialogs.h"
#include "../../core/system/fs.h"
#include "../../core/ui/keyboard.h"
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <algorithm>
#include <functional>

using theme::cur;
void viewer_open(const char *path);

static const size_t MAX_TEXT = 16 * 1024;

class TextEditApp : public App {
 public:
  std::string text;
  char path[160] = "";
  bool modified = false, showKb = true, forceClose = false;
  size_t cursor = 0;
  std::vector<uint32_t> lines;
  int scroll = 0, down = -1;
  OnScreenKeyboard kb;
  bool caretOn = true;
  int touchY = -1, touchScroll = 0;
  static const int LINE_H = 24;
  enum { B_NEW, B_OPEN, B_SAVE, B_KEYS, B_COUNT };

  Rect btn(int i) const {
    if (i == B_KEYS) return Rect(clientW() - 76, 4, 70, 32);
    return Rect(6 + i * 76, 4, 70, 32);
  }
  Rect area() const { return Rect(4, 40, clientW() - 8, (showKb ? clientH() - 196 : clientH() - 4) - 40); }
  Rect textRect() const {
    Rect a = area();
    return Rect(a.x + 8, a.y + 6, a.w - 16, a.h - 12);
  }
  int visible() const { return textRect().h / LINE_H; }
  int maxScroll() const { return (int)lines.size() > visible() ? (int)lines.size() - visible() : 0; }

  void wrap() {
    lines.clear();
    int wrapW = textRect().w - 4;
    size_t i = 0, len = text.size();
    const char *t = text.c_str();
    lines.push_back(0);
    while (i < len) {
      size_t start = lines.back(), lastSpace = 0, j = start;
      int w = 0;
      while (j < len && t[j] != '\n') {
        const char *p = t + j;
        uint32_t cp = utf8_next(p);
        const Glyph *g = font_find(font_ui, cp);
        w += g ? g->adv : 8;
        if (w > wrapW) break;
        if (t[j] == ' ') lastSpace = j;
        j = p - t;
      }
      if (j >= len) break;
      if (t[j] == '\n') {
        lines.push_back(j + 1);
        i = j + 1;
        continue;
      }
      size_t next = lastSpace > start ? lastSpace + 1 : (j > start ? j : j + 1);
      lines.push_back(next);
      i = next;
    }
    if (scroll > maxScroll()) scroll = maxScroll();
  }

  int lineOf(size_t pos) const {
    int l = 0;
    for (size_t i = 0; i < lines.size(); i++)
      if (lines[i] <= pos) l = i;
    return l;
  }
  size_t lineEnd(int l) const {
    size_t e = l + 1 < (int)lines.size() ? lines[l + 1] : text.size();
    if (e > lines[l] && e <= text.size() && text[e - 1] == '\n') e--;
    return e;
  }
  void showCursor() {
    int l = lineOf(cursor);
    if (l < scroll) scroll = l;
    if (l >= scroll + visible()) scroll = l - visible() + 1;
    if (scroll < 0) scroll = 0;
  }
  void updateTitle() {
    char t[48];
    snprintf(t, sizeof(t), "%s%s", path[0] ? fsx::baseName(path) : "Untitled", modified ? " *" : "");
    setTitle(t);
  }
  void changed() {
    modified = true;
    wrap();
    showCursor();
    updateTitle();
    invalidate(area());
  }

  bool load(const char *p) {
    FILE *f = fopen(p, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n > (long)MAX_TEXT) {
      fclose(f);
      return false;
    }
    text.assign(n, 0);
    if (n) fread(&text[0], 1, n, f);
    fclose(f);
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
    snprintf(path, sizeof(path), "%s", p);
    cursor = 0;
    scroll = 0;
    modified = false;
    wrap();
    updateTitle();
    invalidate();
    return true;
  }
  bool saveTo(const char *p) {
    FILE *f = fopen(p, "wb");
    if (!f) {
      wm::message("Text Edit", "Could not save the file (is there an SD card?).");
      return false;
    }
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
    snprintf(path, sizeof(path), "%s", p);
    modified = false;
    updateTitle();
    return true;
  }
  void save(std::function<void()> after = nullptr) {
    if (path[0]) {
      if (saveTo(path) && after) after();
      return;
    }
    char dir[160];
    fsx::join(dir, sizeof(dir), fsx::root(), "Documents");
    int wid = win->id;
    dialogs::saveFile("Save as", dir, "note", "txt", [wid, after](const char *p) {
      Window *w = wm::findWindow(wid);
      if (w && ((TextEditApp *)w->app)->saveTo(p) && after) after();
    });
  }

  void action(int b) {
    int wid = win->id;
    switch (b) {
      case B_NEW:
        if (modified)
          dialogs::confirm("Text Edit", "Discard the changes in this document?", [wid](bool yes) {
            Window *w = wm::findWindow(wid);
            if (!w || !yes) return;
            TextEditApp *t = (TextEditApp *)w->app;
            t->text.clear();
            t->path[0] = 0;
            t->cursor = 0;
            t->modified = false;
            t->wrap();
            t->updateTitle();
            t->invalidate();
          });
        else {
          text.clear();
          path[0] = 0;
          cursor = 0;
          wrap();
          updateTitle();
          invalidate();
        }
        break;
      case B_OPEN: {
        char dir[160];
        fsx::join(dir, sizeof(dir), fsx::root(), "Documents");
        dialogs::openFile("Open", dir, "txt,md,vs,csv,ini,json,log,cfg,html,py", [wid](const char *p) {
          Window *w = wm::findWindow(wid);
          if (w && !((TextEditApp *)w->app)->load(p)) viewer_open(p);   // too big: read-only viewer
        });
        break;
      }
      case B_SAVE: save(); break;
      case B_KEYS:
        showKb = !showKb;
        wrap();
        showCursor();
        invalidate();
        break;
    }
  }

  void insert(const char *s) {
    if (text.size() + strlen(s) > MAX_TEXT) return;
    text.insert(cursor, s);
    cursor += strlen(s);
    changed();
  }
  void backspace() {
    if (!cursor) return;
    size_t p = cursor - 1;
    while (p > 0 && ((uint8_t)text[p] & 0xC0) == 0x80) p--;
    text.erase(p, cursor - p);
    cursor = p;
    changed();
  }

  size_t posAt(int x, int y) const {   // client coordinates -> byte offset
    Rect tr = textRect();
    int l = scroll + (y - tr.y) / LINE_H;
    if (l < 0) return 0;
    if (l >= (int)lines.size()) return text.size();
    size_t i = lines[l], e = lineEnd(l);
    int px = tr.x;
    const char *t = text.c_str();
    while (i < e) {
      const char *p = t + i;
      uint32_t cp = utf8_next(p);
      const Glyph *g = font_find(font_ui, cp);
      int adv = g ? g->adv : 8;
      if (px + adv / 2 > x) break;
      px += adv;
      i = p - t;
    }
    return i;
  }

  void onOpen() override {
    kb.enterKey = true;
    kb.layout(Rect(4, clientH() - 192, clientW() - 8, 188));
    wrap();
    updateTitle();
  }
  uint16_t tickInterval() override { return 500; }
  void onTick(uint32_t) override {
    caretOn = !caretOn;
    int l = lineOf(cursor);
    if (l >= scroll && l < scroll + visible()) invalidate(Rect(textRect().x, textRect().y + (l - scroll) * LINE_H, textRect().w, LINE_H));
  }
  bool onClose() override {
    if (!modified || forceClose) return true;
    int wid = win->id;
    dialogs::confirm("Text Edit", "Save changes before closing?", [wid](bool yes) {
      Window *w = wm::findWindow(wid);
      if (!w) return;
      TextEditApp *t = (TextEditApp *)w->app;
      if (yes)
        t->save([wid]() {
          if (Window *w2 = wm::findWindow(wid)) {
            ((TextEditApp *)w2->app)->forceClose = true;
            wm::close(w2);
          }
        });
      else {
        t->forceClose = true;
        wm::close(w);
      }
    }, "Save", "Don't save");
    return false;
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    static const char *L[B_COUNT] = {"New", "Open", "Save", "Keys"};
    for (int i = 0; i < B_COUNT; i++) ui::button(c, btn(i), L[i], down == i || (i == B_KEYS && showKb));
    Rect a = area();
    ui::field(c, a);
    Rect tr = textRect();
    Rect old = c.clip();
    c.setClip(old.intersect(Rect(c.originX() + a.x + 3, c.originY() + a.y + 3, a.w - 6, a.h - 6)));
    const char *t = text.c_str();
    int cl = lineOf(cursor);
    for (int l = scroll; l < (int)lines.size() && l <= scroll + visible(); l++) {
      size_t st = lines[l], en = lineEnd(l);
      std::string seg(t + st, en - st);
      int y = tr.y + (l - scroll) * LINE_H;
      c.text(tr.x, y, seg.c_str(), font_ui, cur.text);
      if (l == cl && caretOn) {
        std::string pre(t + st, cursor - st);
        int cx = tr.x + Canvas::textWidth(pre.c_str(), font_ui);
        c.fillRect(cx, y + 1, 2, LINE_H - 2, cur.flat ? cur.accent : cur.text);
      }
    }
    c.setClip(old);
    if (showKb) kb.draw(c);
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    // Toolbar
    int hit = -1;
    for (int i = 0; i < B_COUNT; i++)
      if (btn(i).contains(x, y)) hit = i;
    if (e.type == EV_DOWN && e.button == BTN_LEFT && hit >= 0) {
      down = hit;
      invalidate(Rect(0, 0, clientW(), 40));
      return;
    }
    if (down >= 0) {
      if (e.type == EV_UP) {
        int d = down;
        down = -1;
        invalidate(Rect(0, 0, clientW(), 40));
        if (hit == d) action(d);
      }
      return;
    }
    // Keyboard
    if (showKb && (kb.area().inset(-4).contains(x, y) || (e.type == EV_UP && touchY < 0))) {
      char s[8];
      OnScreenKeyboard::Result r = kb.key(e, x, y, s);
      if (r == OnScreenKeyboard::CHAR) insert(s);
      else if (r == OnScreenKeyboard::BACKSPACE) backspace();
      else if (r == OnScreenKeyboard::ENTER) insert("\n");
      if (r != OnScreenKeyboard::NONE) {
        caretOn = true;
        invalidate(kb.area());
      }
      return;
    }
    // Text area
    if (e.type == EV_WHEEL) {
      int ns = scroll - e.wheel * 3;
      scroll = ns < 0 ? 0 : ns > maxScroll() ? maxScroll() : ns;
      invalidate(area());
    } else if (e.type == EV_DOWN && area().contains(x, y)) {
      cursor = posAt(x, y);
      caretOn = true;
      if (e.touch) {
        touchY = y;
        touchScroll = scroll;
      }
      invalidate(area());
    } else if (e.type == EV_MOVE && touchY >= 0) {
      int ns = touchScroll + (touchY - y) / LINE_H;
      ns = ns < 0 ? 0 : ns > maxScroll() ? maxScroll() : ns;
      if (ns != scroll) {
        scroll = ns;
        invalidate(area());
      }
    } else if (e.type == EV_UP)
      touchY = -1;
  }
};

static App *create_textedit_() { return new TextEditApp(); }
App *create_textedit() { return create_textedit_(); }

// Open a file in a new Text Edit window (from Files)
void textedit_open(const char *path) {
  const AppInfo *a = apps::find("text");
  Window *w = wm::open(a);
  if (w && !((TextEditApp *)w->app)->load(path)) {
    wm::close(w);
    viewer_open(path);
  }
}
