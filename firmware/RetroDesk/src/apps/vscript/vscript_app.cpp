// RetroDesk – VScript app: lists scripts (/sd/Scripts plus built-in examples), runs them,
// shows their output; scripts that call `window` get their own window.
#include "vscript.h"
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/window/dialogs.h"
#include "../../core/system/fs.h"
#include "../../core/system/platform.h"
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

using theme::cur;
void textedit_open(const char *path);

// ---- built-in examples (work without an SD card) -----------------------------------------
static const struct {
  const char *name, *code;
} EXAMPLES[] = {
    {"hello.vs", "# Your first script\nname = \"RetroDesk\"\nprint \"Hello from \" + name + \"!\"\nfor i = 1 to 5\n  print \"line \" + str(i) + \": \" + str(i * i)\nend\n"},
    {"clicker.vs", "window \"Clicker\", 260, 160\nclicks = 0\nfunc show()\n  cls white\n  text 20, 20, \"Clicks: \" + str(clicks), black\nend\nfunc more()\n  clicks = clicks + 1\n  show()\nend\nfunc reset()\n  clicks = 0\n  show()\nend\nbutton \"Click me\", 20, 70, 110, 36, more\nbutton \"Reset\", 140, 70, 100, 36, reset\nshow()\n"},
    {"bounce.vs", "window \"Bounce\", 300, 220\nx = 40\ny = 40\ndx = 4\ndy = 3\nfunc tick()\n  x = x + dx\n  y = y + dy\n  if x < 12 or x > 288\n    dx = -dx\n  end\n  if y < 12 or y > 208\n    dy = -dy\n  end\n  cls black\n  disc x, y, 12, yellow\n  text 8, 6, \"click to change colour\", grey\nend\nfunc onClick(cx, cy)\n  dx = rnd(9) - 4\n  dy = rnd(9) - 4\nend\ntimer 40, tick\n"},
    {"paint.vs", "window \"Dots\", 300, 220\ncls white\ntext 10, 8, \"Click to draw circles\", grey\nfunc onClick(x, y)\n  circle x, y, 6 + rnd(20), rgb(rnd(255), rnd(255), rnd(255))\nend\n"},
};

// ---- the window of a running script --------------------------------------------------------
class ScriptWindow : public App {
 public:
  vs::Script *s = nullptr;
  int pressed = -1;
  uint32_t lastTimer = 0;
  ~ScriptWindow() { delete s; }
  void showError() {
    if (!s->error.empty()) {
      wm::message("VScript error", s->error.c_str());
      s->timerMs = 0;
    }
  }
  uint16_t tickInterval() override { return s && s->timerMs ? 20 : 0; }
  void onTick(uint32_t now) override {
    if (!s->timerMs || now - lastTimer < (uint32_t)s->timerMs) return;
    lastTimer = now;
    s->call(s->timerFn);
    showError();
    if (s->dirty) {
      s->dirty = false;
      invalidate();
    }
  }
  void onDraw(Canvas &c, const Rect &r) override {
    c.fillRect(r, s->background);
    for (const vs::DrawCmd &d : s->draw) {
      switch (d.op) {
        case 0: c.rect(d.a, d.b, d.c, d.d, d.color); break;
        case 1: c.fillRect(d.a, d.b, d.c, d.d, d.color); break;
        case 2: c.line(d.a, d.b, d.c, d.d, d.color); break;
        case 3: c.circle(d.a, d.b, d.c, d.color); break;
        case 4: c.fillCircle(d.a, d.b, d.c, d.color); break;
        case 5: c.text(d.a, d.b, d.text.c_str(), font_ui, d.color); break;
      }
    }
    for (size_t i = 0; i < s->buttons.size(); i++) {
      const vs::Button &b = s->buttons[i];
      ui::button(c, Rect(b.x, b.y, b.w, b.h), b.label.c_str(), pressed == (int)i);
    }
  }
  void onMouse(const InputEvent &e, int x, int y) override {
    if (e.type == EV_DOWN && e.button == BTN_LEFT) {
      for (size_t i = 0; i < s->buttons.size(); i++) {
        const vs::Button &b = s->buttons[i];
        if (Rect(b.x, b.y, b.w, b.h).contains(x, y)) {
          pressed = i;
          invalidate();
          return;
        }
      }
      if (s->hasFunc("onclick")) {
        s->call("onclick", {vs::Val((double)x), vs::Val((double)y)});
        showError();
        if (s->dirty) {
          s->dirty = false;
          invalidate();
        }
      }
    } else if (e.type == EV_UP && pressed >= 0) {
      int p = pressed;
      pressed = -1;
      const vs::Button &b = s->buttons[p];
      bool in = Rect(b.x, b.y, b.w, b.h).contains(x, y);
      std::string h = b.handler;
      invalidate();
      if (in && !h.empty()) {
        s->call(h);
        showError();
        s->dirty = false;
        invalidate();
      }
    }
  }
};
static App *makeScriptWindow() { return new ScriptWindow(); }
static AppInfo SCRIPT_INFO = {"scriptwin", "Script", GROUP_HIDDEN, &ICON_SCRIPT, makeScriptWindow, 300, 200, false, false};

// Run a script; output goes to `out` (may be null). Returns false on error.
static bool runScript(const std::string &code, const char *name, std::string *out) {
  vs::Script *s = new vs::Script();
  bool ok = s->load(code) && s->runMain();
  if (out) *out = s->output + (s->error.empty() ? "" : "Error " + s->error + "\n");
  if (!ok) {
    if (!out) wm::message("VScript error", s->error.c_str());
    delete s;
    return false;
  }
  if (!s->wantWindow) {
    delete s;
    return true;
  }
  SCRIPT_INFO.w = s->winW < 120 ? 120 : s->winW > 460 ? 460 : s->winW;
  SCRIPT_INFO.h = s->winH < 80 ? 80 : s->winH > 380 ? 380 : s->winH;
  Window *w = wm::open(&SCRIPT_INFO);
  if (!w) {
    delete s;
    return false;
  }
  snprintf(w->title, sizeof(w->title), "%s", s->title.c_str());
  ((ScriptWindow *)w->app)->s = s;
  s->dirty = false;
  wm::invalidateWindow(w);
  (void)name;
  return true;
}

static bool readFile(const char *path, std::string &out) {
  FILE *f = fopen(path, "rb");
  if (!f) return false;
  char buf[512];
  size_t n;
  out.clear();
  while ((n = fread(buf, 1, sizeof(buf), f)) > 0 && out.size() < 32768) out.append(buf, n);
  fclose(f);
  return true;
}

// From Files: run a .vs file
void vscript_run(const char *path) {
  std::string code;
  if (!readFile(path, code)) {
    wm::message("VScript", "Could not read the script.");
    return;
  }
  std::string out;
  bool ok = runScript(code, fsx::baseName(path), &out);
  if (!out.empty() || !ok) wm::message(ok ? "Script output" : "VScript error", out.substr(0, 190).c_str());
}

// ---- launcher ------------------------------------------------------------------------------
class VScriptApp : public App {
  struct Item {
    std::string name, path;   // path empty = built-in example
    int example = -1;
  };
  std::vector<Item> items;
  int sel = 0, down = -1, scroll = 0;
  std::string output = "Pick a script and press Run.\nScripts live in SD:/Scripts (*.vs).";
  enum { B_RUN, B_EDIT, B_NEW, B_COUNT };
  static const int ROW_H = 28;
  Rect listR() const { return Rect(6, 6, 170, clientH() - 12); }
  Rect btn(int i) const { return Rect(184 + i * ((clientW() - 190) / 3), 6, (clientW() - 190) / 3 - 6, 32); }
  Rect outR() const { return Rect(184, 44, clientW() - 190, clientH() - 50); }
  void dir(char *p, size_t n) { fsx::join(p, n, fsx::root(), "Scripts"); }

  void load() {
    items.clear();
    char d[160];
    dir(d, sizeof(d));
    std::vector<fsx::Entry> es;
    if (fsx::list(d, es))
      for (auto &e : es)
        if (!e.dir && !strcmp(fsx::ext(e.name), "vs")) {
          char p[160];
          fsx::join(p, sizeof(p), d, e.name);
          items.push_back(Item{e.name, p, -1});
        }
    for (int i = 0; i < (int)(sizeof(EXAMPLES) / sizeof(EXAMPLES[0])); i++) items.push_back(Item{std::string("demo: ") + EXAMPLES[i].name, "", i});
    if (sel >= (int)items.size()) sel = 0;
  }
  void action(int b) {
    if (b == B_RUN && sel < (int)items.size()) {
      std::string code;
      if (items[sel].example >= 0) code = EXAMPLES[items[sel].example].code;
      else if (!readFile(items[sel].path.c_str(), code)) {
        output = "Could not read the file.";
        invalidate(outR());
        return;
      }
      std::string out;
      bool ok = runScript(code, items[sel].name.c_str(), &out);
      output = out.empty() ? (ok ? "(finished, no output)" : "") : out;
      invalidate(outR());
    } else if (b == B_EDIT && sel < (int)items.size()) {
      if (items[sel].example >= 0) {   // copy the example to the card first
        char d[160], p[160];
        dir(d, sizeof(d));
        if (!fsx::isDir(d)) fsx::makeDir(d);
        fsx::join(p, sizeof(p), d, EXAMPLES[items[sel].example].name);
        FILE *f = fopen(p, "wb");
        if (!f) {
          wm::message("VScript", "Insert an SD card to edit scripts.");
          return;
        }
        fputs(EXAMPLES[items[sel].example].code, f);
        fclose(f);
        textedit_open(p);
        load();
        invalidate();
      } else
        textedit_open(items[sel].path.c_str());
    } else if (b == B_NEW) {
      char d[160];
      dir(d, sizeof(d));
      int wid = win->id;
      dialogs::saveFile("New script", d, "myscript", "vs", [wid](const char *p) {
        FILE *f = fopen(p, "wb");
        if (!f) {
          wm::message("VScript", "Insert an SD card to save scripts.");
          return;
        }
        fputs("# New VScript\nprint \"Hello!\"\n", f);
        fclose(f);
        textedit_open(p);
        if (Window *w = wm::findWindow(wid)) {
          ((VScriptApp *)w->app)->load();
          w->app->invalidate();
        }
      });
    }
  }

 public:
  void onOpen() override { load(); }
  void onFocus(bool f) override {
    if (f) {
      load();
      invalidate(listR());
    }
  }
  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    Rect l = listR();
    ui::field(c, l);
    Rect old = c.clip();
    c.setClip(old.intersect(Rect(c.originX() + l.x + 2, c.originY() + l.y + 2, l.w - 4, l.h - 4)));
    for (int i = scroll; i < (int)items.size(); i++) {
      Rect r(l.x + 2, l.y + 2 + (i - scroll) * ROW_H, l.w - 4, ROW_H);
      if (r.y > l.bottom()) break;
      bool hl = i == sel;
      if (hl) c.fillRect(r, cur.select);
      c.textAligned(Rect(r.x + 6, r.y, r.w - 8, r.h), items[i].name.c_str(), font_ui, hl ? cur.selectText : (items[i].example >= 0 ? cur.textDim : cur.text), ALIGN_LEFT);
    }
    c.setClip(old);
    static const char *L[B_COUNT] = {"Run", "Edit", "New"};
    for (int i = 0; i < B_COUNT; i++) ui::button(c, btn(i), L[i], down == i, true, i == B_RUN);
    Rect o = outR();
    c.fillRect(o, 0x0000);
    if (!cur.flat) ui::bevel(c, o, false);
    c.setClip(old.intersect(Rect(c.originX() + o.x + 3, c.originY() + o.y + 3, o.w - 6, o.h - 6)));
    // last lines of the output that fit
    std::vector<std::string> lines;
    size_t st = 0;
    while (st < output.size()) {
      size_t e = output.find('\n', st);
      if (e == std::string::npos) e = output.size();
      lines.push_back(output.substr(st, e - st));
      st = e + 1;
    }
    int maxL = (o.h - 8) / 22;
    int first = (int)lines.size() > maxL ? (int)lines.size() - maxL : 0;
    for (int i = first; i < (int)lines.size(); i++) c.text(o.x + 6, o.y + 4 + (i - first) * 22, lines[i].c_str(), font_mono, hex565(0x5CE65C));
    c.setClip(old);
  }
  void onMouse(const InputEvent &e, int x, int y) override {
    int hit = -1;
    for (int i = 0; i < B_COUNT; i++)
      if (btn(i).contains(x, y)) hit = i;
    if (e.type == EV_DOWN && e.button == BTN_LEFT && hit >= 0) {
      down = hit;
      invalidate(Rect(180, 0, clientW() - 180, 40));
      return;
    }
    if (down >= 0) {
      if (e.type == EV_UP) {
        int d = down;
        down = -1;
        invalidate(Rect(180, 0, clientW() - 180, 40));
        if (hit == d) action(d);
      }
      return;
    }
    if (e.type == EV_WHEEL) {
      scroll -= e.wheel * 2;
      int m = (int)items.size() - (listR().h - 4) / ROW_H;
      if (scroll > m) scroll = m;
      if (scroll < 0) scroll = 0;
      invalidate(listR());
    } else if (e.type == EV_DOWN && listR().contains(x, y)) {
      int i = scroll + (y - listR().y - 2) / ROW_H;
      if (i < (int)items.size()) {
        bool again = i == sel;
        sel = i;
        invalidate(listR());
        if (again) action(B_RUN);
      }
    }
  }
};

App *create_vscript() { return new VScriptApp(); }
