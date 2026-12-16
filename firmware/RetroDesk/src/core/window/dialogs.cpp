// RetroDesk – dialogs
#include "dialogs.h"
#include "wm.h"
#include "../ui/keyboard.h"
#include "../gfx/screen.h"
#include "../system/fs.h"
#include "../system/platform.h"
#include <vector>
#include <string>
#include <string.h>
#include <stdio.h>

using theme::cur;

// ---- Yes / No ------------------------------------------------------------------------------
class ConfirmBox : public App {
 public:
  char text[200], yes[16], no[16];
  std::function<void(bool)> done;
  int down = -1;
  Rect btn(int i) const { return Rect(clientW() - 236 + i * 116, clientH() - 46, 104, 34); }
  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    c.icon(14, 16, ICON_ABOUT, 3);
    c.textWrap(Rect(64, 18, s.w - 78, s.h - 70), text, font_ui, cur.text);
    ui::button(c, btn(0), yes, down == 0, true, true);
    ui::button(c, btn(1), no, down == 1);
  }
  void onMouse(const InputEvent &e, int x, int y) override {
    int hit = btn(0).contains(x, y) ? 0 : btn(1).contains(x, y) ? 1 : -1;
    if (e.type == EV_DOWN && e.button == BTN_LEFT) down = hit;
    else if (e.type == EV_UP && down >= 0) {
      bool fire = hit == down;
      int which = down;
      down = -1;
      if (fire) {
        auto cb = done;
        close();   // deletes this object
        if (cb) cb(which == 0);
        return;
      }
    }
    invalidate(Rect(0, clientH() - 50, clientW(), 50));
  }
  bool onClose() override { return true; }
};

static App *makeConfirm() { return new ConfirmBox(); }
static const AppInfo CONFIRM_INFO = {"confirm", "Question", GROUP_HIDDEN, &ICON_ABOUT, makeConfirm, 380, 160, false, false};

// ---- Text input with keyboard ---------------------------------------------------------------
class PromptBox : public App {
 public:
  char label[64], text[96];
  bool password = false, reveal = false;
  std::function<void(const char *)> done;
  OnScreenKeyboard kb;
  int down = -1;
  bool caret = true;

  Rect field() const { return Rect(10, 32, clientW() - 20, 38); }
  Rect showBox() const { return Rect(clientW() - 90, 6, 84, 24); }
  Rect btn(int i) const { return Rect(clientW() - 236 + i * 116, clientH() - 44, 104, 34); }
  void onOpen() override { kb.layout(Rect(6, 78, clientW() - 12, clientH() - 78 - 50)); }
  uint16_t tickInterval() override { return 500; }
  void onTick(uint32_t) override {
    caret = !caret;
    invalidate(field());
  }
  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    c.text(12, 6, label, font_ui, cur.text);
    if (password) ui::checkbox(c, showBox().x, showBox().y, "Show", reveal);
    Rect f = field();
    ui::field(c, f);
    char shown[96];
    if (password && !reveal) {
      size_t n = 0;
      for (const char *p = text; *p; p++)
        if (((uint8_t)*p & 0xC0) != 0x80 && n < sizeof(shown) - 1) shown[n++] = '*';
      shown[n] = 0;
    } else
      snprintf(shown, sizeof(shown), "%s", text);
    // Keep the end of long text visible
    const char *p = shown;
    while (Canvas::textWidth(p, font_ui) > f.w - 20 && *p) {
      p++;
      while (((uint8_t)*p & 0xC0) == 0x80) p++;
    }
    Rect old = c.clip();
    c.setClip(old.intersect(Rect(c.originX() + f.x + 3, c.originY() + f.y + 3, f.w - 6, f.h - 6)));
    int w = c.textAligned(Rect(f.x + 8, f.y, f.w, f.h), p, font_ui, cur.text, ALIGN_LEFT);
    if (caret) c.fillRect(f.x + 9 + w, f.y + 8, 2, f.h - 16, cur.text);
    c.setClip(old);
    kb.draw(c);
    ui::button(c, btn(0), "OK", down == 0, true, true);
    ui::button(c, btn(1), "Cancel", down == 1);
  }
  void finish(bool ok) {
    auto cb = done;
    char t[96];
    snprintf(t, sizeof(t), "%s", text);
    close();
    if (ok && cb) cb(t);
  }
  void onMouse(const InputEvent &e, int x, int y) override {
    if (kb.area().inset(-4).contains(x, y) || (e.type != EV_DOWN && down < 0)) {
      OnScreenKeyboard::Result r = kb.mouse(e, x, y, text, sizeof(text));
      if (r == OnScreenKeyboard::ENTER) {
        finish(true);
        return;
      }
      if (r != OnScreenKeyboard::NONE || e.type == EV_DOWN) {
        caret = true;
        invalidate(Rect(0, field().y, clientW(), clientH() - field().y - 48));
      }
      return;
    }
    int hit = btn(0).contains(x, y) ? 0 : btn(1).contains(x, y) ? 1 : -1;
    if (e.type == EV_DOWN && e.button == BTN_LEFT) {
      if (password && showBox().contains(x, y)) {
        reveal = !reveal;
        invalidate(Rect(0, 0, clientW(), field().bottom()));
        return;
      }
      down = hit;
    } else if (e.type == EV_UP && down >= 0) {
      int which = down;
      down = -1;
      if (hit == which) {
        finish(which == 0);
        return;
      }
    }
    invalidate(Rect(0, clientH() - 48, clientW(), 48));
  }
};

static App *makePrompt() { return new PromptBox(); }
static AppInfo PROMPT_INFO = {"prompt", "Input", GROUP_HIDDEN, &ICON_RENAME, makePrompt, 460, 340, false, false};

// ---- File picker ------------------------------------------------------------------------------
class FilePicker : public App {
 public:
  char dir[160], exts[48];
  std::vector<fsx::Entry> items;
  std::function<void(const char *)> done;
  int sel = -1, scroll = 0, down = -1;
  uint32_t lastClick = 0;
  static const int ROW_H = 30;
  Rect pathR() const { return Rect(8, 6, clientW() - 16, 26); }
  Rect listR() const { return Rect(8, 38, clientW() - 16, clientH() - 38 - 52); }
  Rect btn(int i) const { return Rect(clientW() - 236 + i * 116, clientH() - 44, 104, 34); }
  Rect upBtn() const { return Rect(8, clientH() - 44, 80, 34); }
  int visible() const { return (listR().h - 4) / ROW_H; }
  bool match(const fsx::Entry &e) const {
    if (e.dir || !exts[0]) return true;
    const char *x = fsx::ext(e.name);
    char list[48];
    snprintf(list, sizeof(list), "%s", exts);
    for (char *t = strtok(list, ","); t; t = strtok(nullptr, ","))
      if (!strcmp(t, x)) return true;
    return false;
  }
  void load() {
    std::vector<fsx::Entry> all;
    fsx::list(dir, all);
    items.clear();
    for (auto &e : all)
      if (match(e)) items.push_back(e);
    sel = -1;
    scroll = 0;
    invalidate();
  }
  void finish(bool ok) {
    char p[160] = "";
    if (ok && sel >= 0) fsx::join(p, sizeof(p), dir, items[sel].name);
    auto cb = done;
    close();
    if (ok && p[0] && cb) cb(p);
  }
  void activate(int i) {
    if (items[i].dir) {
      char p[160];
      fsx::join(p, sizeof(p), dir, items[i].name);
      snprintf(dir, sizeof(dir), "%s", p);
      load();
    } else {
      sel = i;
      finish(true);
    }
  }
  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    Rect pr = pathR();
    char shown[170];
    snprintf(shown, sizeof(shown), "SD:%s/", dir + strlen(fsx::root()));
    c.textAligned(pr, shown, font_ui_b, cur.text, ALIGN_LEFT);
    Rect l = listR();
    ui::field(c, l);
    Rect old = c.clip();
    c.setClip(old.intersect(Rect(c.originX() + l.x + 2, c.originY() + l.y + 2, l.w - 4, l.h - 4)));
    if (items.empty()) c.textAligned(Rect(l.x, l.y + 10, l.w, 24), "No files here", font_ui, cur.textDim);
    for (int i = scroll; i < (int)items.size() && i <= scroll + visible(); i++) {
      Rect r(l.x + 2, l.y + 2 + (i - scroll) * ROW_H, l.w - 4, ROW_H);
      bool hl = i == sel;
      if (hl) c.fillRect(r, cur.select);
      c.icon(r.x + 4, r.y + 3, items[i].dir ? ICON_FOLDER : ICON_TEXT, 2);
      c.textAligned(Rect(r.x + 34, r.y, r.w - 40, r.h), items[i].name, font_ui, hl ? cur.selectText : cur.text, ALIGN_LEFT);
    }
    c.setClip(old);
    ui::button(c, upBtn(), "Up", down == 2, strcmp(dir, fsx::root()) != 0);
    ui::button(c, btn(0), "Open", down == 0, sel >= 0, true);
    ui::button(c, btn(1), "Cancel", down == 1);
  }
  void onMouse(const InputEvent &e, int x, int y) override {
    if (e.type == EV_WHEEL) {
      int m = (int)items.size() - visible();
      scroll -= e.wheel * 3;
      if (scroll > m) scroll = m;
      if (scroll < 0) scroll = 0;
      invalidate(listR());
      return;
    }
    int hit = btn(0).contains(x, y) ? 0 : btn(1).contains(x, y) ? 1 : upBtn().contains(x, y) ? 2 : -1;
    if (e.type == EV_DOWN && e.button == BTN_LEFT) {
      if (hit >= 0) {
        down = hit;
        invalidate(Rect(0, clientH() - 50, clientW(), 50));
        return;
      }
      if (listR().contains(x, y)) {
        int i = scroll + (y - listR().y - 2) / ROW_H;
        if (i >= (int)items.size()) return;
        uint32_t now = plat::millis();
        bool dbl = i == sel && (now - lastClick < 450 || e.touch);
        lastClick = now;
        sel = i;
        invalidate();
        if (dbl) activate(i);
      }
    } else if (e.type == EV_UP && down >= 0) {
      int d = down;
      down = -1;
      invalidate(Rect(0, clientH() - 50, clientW(), 50));
      if (hit != d) return;
      if (d == 0 && sel >= 0) activate(sel);
      else if (d == 1) finish(false);
      else if (d == 2 && strcmp(dir, fsx::root())) {
        fsx::parent(dir);
        load();
      }
    }
  }
};
static App *makePicker() { return new FilePicker(); }
static const AppInfo PICKER_INFO = {"picker", "Open", GROUP_HIDDEN, &ICON_FOLDER, makePicker, 380, 340, false, false};

namespace dialogs {
void openFile(const char *title, const char *dir, const char *exts, std::function<void(const char *)> done) {
  Window *w = wm::open(&PICKER_INFO);
  if (!w) return;
  snprintf(w->title, sizeof(w->title), "%s", title);
  FilePicker *p = (FilePicker *)w->app;
  snprintf(p->dir, sizeof(p->dir), "%s", fsx::isDir(dir) ? dir : fsx::root());
  snprintf(p->exts, sizeof(p->exts), "%s", exts ? exts : "");
  p->done = done;
  p->load();
}

void saveFile(const char *title, const char *dir, const char *defName, const char *ext, std::function<void(const char *)> done) {
  std::string d = dir, x = ext ? ext : "";
  if (!fsx::isDir(dir)) fsx::makeDir(dir);
  prompt(title, "File name:", defName, [d, x, done](const char *name) {
    if (!name[0]) return;
    char nm[96], p[160];
    snprintf(nm, sizeof(nm), "%s", name);
    if (x.size() && strcmp(fsx::ext(nm), x.c_str())) snprintf(nm, sizeof(nm), "%s.%s", name, x.c_str());
    fsx::join(p, sizeof(p), fsx::isDir(d.c_str()) ? d.c_str() : fsx::root(), nm);
    std::string path = p;
    if (fsx::exists(p))
      confirm("Save", "A file with this name already exists. Replace it?", [path, done](bool yes) {
        if (yes) done(path.c_str());
      });
    else
      done(p);
  });
}

void confirm(const char *title, const char *text, std::function<void(bool)> done, const char *yes, const char *no) {
  Window *w = wm::open(&CONFIRM_INFO);
  if (!w) return;
  snprintf(w->title, sizeof(w->title), "%s", title);
  ConfirmBox *b = (ConfirmBox *)w->app;
  snprintf(b->text, sizeof(b->text), "%s", text);
  snprintf(b->yes, sizeof(b->yes), "%s", yes);
  snprintf(b->no, sizeof(b->no), "%s", no);
  b->done = done;
}

void prompt(const char *title, const char *label, const char *initial, std::function<void(const char *)> done, bool password) {
  // Fit the keyboard to the screen width
  PROMPT_INFO.w = screen::width() - 2 * metrics::BORDER - 8 < 460 ? screen::width() - 2 * metrics::BORDER - 8 : 460;
  Window *w = wm::open(&PROMPT_INFO);
  if (!w) return;
  snprintf(w->title, sizeof(w->title), "%s", title);
  PromptBox *b = (PromptBox *)w->app;
  snprintf(b->label, sizeof(b->label), "%s", label);
  snprintf(b->text, sizeof(b->text), "%s", initial ? initial : "");
  b->password = password;
  b->done = done;
  b->onOpen();
}
}  // namespace dialogs
