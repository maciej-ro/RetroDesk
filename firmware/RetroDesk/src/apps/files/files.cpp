// RetroDesk – Files: file manager for the SD card
// Toolbar: up, new folder, copy, cut, paste, rename, delete. Double click (or tap a selected
// item) opens it: folders are entered, text files open in the viewer. Right click = menu.
// Middle mouse button = folder up.
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/audio/sound.h"
#include "../../core/window/dialogs.h"
#include "../../core/system/fs.h"
#include "../../core/system/platform.h"
#include "../../core/gfx/screen.h"
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

void viewer_open(const char *path);   // apps/viewer
void textedit_open(const char *path); // apps/textedit
void browser_open(const char *url);   // apps/browser
void imageview_open(const char *path); // apps/imageview
void music_open(const char *path);     // apps/music
void vscript_run(const char *path);   // apps/vscript

using theme::cur;

static char clipPath[160] = "";   // shared clipboard (survives closing the window)
static bool clipCut = false;

class FilesApp : public App {
  enum { T_UP, T_NEWDIR, T_COPY, T_CUT, T_PASTE, T_RENAME, T_DELETE, T_COUNT };
  char cwd[160];
  std::vector<fsx::Entry> items;
  int sel = -1, scroll = 0;
  int downTool = -1;
  bool dragThumb = false;
  int dragOff = 0;
  uint32_t lastClick = 0;
  int lastClickIdx = -1;
  bool ok = false;
  fsx::CopyJob job;
  char status[80] = "";

  static const int ROW_H = 30, TOOL = 40;
  Rect toolRect(int i) const { return Rect(6 + i * (TOOL + 4) + (i >= 2 ? 8 : 0) + (i >= 5 ? 8 : 0), 4, TOOL, 34); }
  Rect pathRect() const { return Rect(6, 44, clientW() - 12, 28); }
  Rect listRect() const { return Rect(6, 76, clientW() - 12, clientH() - 76 - 28); }
  Rect statusRect() const { return Rect(0, clientH() - 26, clientW(), 26); }
  Rect scrollbar() const {
    Rect l = listRect();
    return Rect(l.right() - 16, l.y + 2, 14, l.h - 4);
  }
  int visibleRows() const { return (listRect().h - 4) / ROW_H; }
  int maxScroll() const { return (int)items.size() > visibleRows() ? (int)items.size() - visibleRows() : 0; }
  Rect thumb() const {
    Rect sb = scrollbar();
    int n = items.size(), v = visibleRows();
    if (n <= v) return Rect();
    int th = sb.h * v / n;
    if (th < 24) th = 24;
    int ty = sb.y + (sb.h - th) * scroll / maxScroll();
    return Rect(sb.x, ty, sb.w, th);
  }
  Rect rowRect(int i) const {
    Rect l = listRect();
    return Rect(l.x + 2, l.y + 2 + (i - scroll) * ROW_H, l.w - 20, ROW_H);
  }

  const Icon &iconFor(const fsx::Entry &e) const {
    if (e.dir) return ICON_FOLDER;
    const char *x = fsx::ext(e.name);
    if (!strcmp(x, "mp3") || !strcmp(x, "wav") || !strcmp(x, "ogg")) return ICON_MUSIC;
    if (!strcmp(x, "bmp") || !strcmp(x, "png") || !strcmp(x, "jpg") || !strcmp(x, "jpeg") || !strcmp(x, "gif")) return ICON_IMAGE;
    if (!strcmp(x, "vs")) return ICON_SCRIPT;
    if (!strcmp(x, "csv")) return ICON_SHEET;
    return ICON_TEXT;
  }
  static bool isText(const char *name) {
    static const char *T[] = {"txt", "md", "vs", "csv", "ini", "json", "log", "cfg", "c", "cpp", "h", "py", "xml", "htm"};
    const char *x = fsx::ext(name);
    for (const char *t : T)
      if (!strcmp(x, t)) return true;
    return false;
  }

  void refresh(const char *selectName = nullptr) {
    ok = fsx::list(cwd, items);
    sel = -1;
    if (selectName)
      for (size_t i = 0; i < items.size(); i++)
        if (!strcmp(items[i].name, selectName)) sel = i;
    if (scroll > maxScroll()) scroll = maxScroll();
    if (sel >= 0 && (sel < scroll || sel >= scroll + visibleRows())) scroll = sel > maxScroll() ? maxScroll() : sel;
    updateStatus();
    invalidate();
  }
  void updateStatus() {
    if (job.active()) {
      int pct = job.totalBytes() ? (int)((uint64_t)job.doneBytes() * 100 / job.totalBytes()) : 0;
      snprintf(status, sizeof(status), "Copying %s… %d%%", job.current(), pct);
      return;
    }
    plat::SysInfo si;
    plat::sysInfo(si);
    char fr[16];
    fsx::sizeText(si.sdTotal - si.sdUsed, fr, sizeof(fr));
    snprintf(status, sizeof(status), "%d item%s · %s free%s", (int)items.size(), items.size() == 1 ? "" : "s", fr,
             clipPath[0] ? (clipCut ? " · 1 to move" : " · 1 copied") : "");
  }
  void enter(const char *name) {
    char p[160];
    fsx::join(p, sizeof(p), cwd, name);
    snprintf(cwd, sizeof(cwd), "%s", p);
    scroll = 0;
    refresh();
  }
  bool up() {
    if (!strcmp(cwd, fsx::root())) return false;
    char from[64];
    snprintf(from, sizeof(from), "%s", fsx::baseName(cwd));
    fsx::parent(cwd);
    refresh(from);
    return true;
  }
  void selectedPath(char *out, size_t n) const { fsx::join(out, n, cwd, items[sel].name); }

  void openItem(int i) {
    if (i < 0 || i >= (int)items.size()) return;
    if (items[i].dir) {
      enter(items[i].name);
      return;
    }
    char p[160];
    fsx::join(p, sizeof(p), cwd, items[i].name);
    const char *x = fsx::ext(items[i].name);
    if (!strcmp(x, "vs")) vscript_run(p);
    else if (!strcmp(x, "html") || !strcmp(x, "htm")) {
      std::string u = std::string("file://") + p;
      browser_open(u.c_str());
    } else if (!strcmp(x, "jpg") || !strcmp(x, "jpeg") || !strcmp(x, "png") || !strcmp(x, "bmp")) imageview_open(p);
    else if (!strcmp(x, "mp3") || !strcmp(x, "wav")) music_open(p);
    else if (isText(items[i].name)) textedit_open(p);
    else wm::message("Files", "There is no app for this file type yet.");
  }

  bool toolEnabled(int t) const {
    if (!ok || job.active()) return t == T_UP && ok && strcmp(cwd, fsx::root());
    switch (t) {
      case T_UP: return strcmp(cwd, fsx::root()) != 0;
      case T_NEWDIR: return true;
      case T_PASTE: return clipPath[0] != 0;
      default: return sel >= 0;
    }
  }

  void action(int t) {
    if (!toolEnabled(t)) return;
    int wid = win->id;
    switch (t) {
      case T_UP: up(); break;
      case T_NEWDIR:
        dialogs::prompt("New folder", "Folder name:", "New folder", [wid](const char *name) {
          Window *w = wm::findWindow(wid);
          if (!w || !name[0]) return;
          FilesApp *f = (FilesApp *)w->app;
          char p[160];
          fsx::join(p, sizeof(p), f->cwd, name);
          if (!fsx::makeDir(p)) wm::message("Files", "Could not create the folder.");
          f->refresh(name);
        });
        break;
      case T_COPY:
      case T_CUT:
        selectedPath(clipPath, sizeof(clipPath));
        clipCut = t == T_CUT;
        updateStatus();
        invalidate();
        break;
      case T_PASTE:
        if (!fsx::exists(clipPath)) {
          clipPath[0] = 0;
          wm::message("Files", "The copied item does not exist any more.");
        } else if (job.start(clipPath, cwd, clipCut)) {
          screen::setCursor(CURSOR_BUSY);
        } else if (job.failed()) {
          wm::message("Files", "Cannot paste here (same name already exists, or a folder into itself).");
        } else {   // moved instantly by renaming
          char nm[64];
          snprintf(nm, sizeof(nm), "%s", fsx::baseName(clipPath));
          clipPath[0] = 0;
          refresh(nm);
          return;
        }
        if (clipCut && !job.active()) clipPath[0] = 0;
        updateStatus();
        invalidate();
        break;
      case T_RENAME: {
        char old[64];
        snprintf(old, sizeof(old), "%s", items[sel].name);
        dialogs::prompt("Rename", "New name:", old, [wid, old](const char *name) {
          Window *w = wm::findWindow(wid);
          if (!w || !name[0] || !strcmp(name, old)) return;
          FilesApp *f = (FilesApp *)w->app;
          char a[160], b[160];
          fsx::join(a, sizeof(a), f->cwd, old);
          fsx::join(b, sizeof(b), f->cwd, name);
          if (!fsx::renameTo(a, b)) wm::message("Files", "Could not rename (does that name already exist?).");
          f->refresh(name);
        });
        break;
      }
      case T_DELETE: {
        char q[160], name[64];
        snprintf(name, sizeof(name), "%s", items[sel].name);
        snprintf(q, sizeof(q), "Delete \"%s\"%s? This cannot be undone.", name, items[sel].dir ? " and everything inside" : "");
        dialogs::confirm("Delete", q, [wid, name](bool yes) {
          Window *w = wm::findWindow(wid);
          if (!w || !yes) return;
          FilesApp *f = (FilesApp *)w->app;
          char p[160];
          fsx::join(p, sizeof(p), f->cwd, name);
          if (!fsx::removeAll(p)) wm::message("Files", "Could not delete it.");
          else snd::play(snd::S_TRASH);
          f->refresh();
        });
        break;
      }
    }
  }

  void contextMenu(int x, int y) {
    std::vector<MenuItem> v;
    if (sel >= 0) {
      v.push_back(MenuItem{"Open", nullptr, 100});
      v.push_back(MenuItem{"", nullptr, -1});
      v.push_back(MenuItem{"Copy", &ICON_COPY, T_COPY});
      v.push_back(MenuItem{"Cut", &ICON_CUT, T_CUT});
    }
    MenuItem p{"Paste", &ICON_PASTE, T_PASTE};
    p.enabled = toolEnabled(T_PASTE);
    v.push_back(p);
    if (sel >= 0) {
      v.push_back(MenuItem{"Rename", &ICON_RENAME, T_RENAME});
      v.push_back(MenuItem{"Delete", &ICON_TRASH, T_DELETE});
    }
    v.push_back(MenuItem{"", nullptr, -1});
    v.push_back(MenuItem{"New folder", &ICON_NEWFOLDER, T_NEWDIR});
    int wid = win->id;
    Rect c = win->client();
    wm::popup(v, c.x + x, c.y + y, [wid](int id) {
      Window *w = wm::findWindow(wid);
      if (!w) return;
      FilesApp *f = (FilesApp *)w->app;
      if (id == 100) f->openItem(f->sel);
      else f->action(id);
    });
  }

 public:
  void onOpen() override {
    snprintf(cwd, sizeof(cwd), "%s", fsx::root());
    refresh();
  }
  uint16_t tickInterval() override { return job.active() ? 20 : 2000; }
  void onTick(uint32_t) override {
    if (job.active()) {
      job.step(24 * 1024);
      if (!job.active()) {
        screen::setCursor(CURSOR_ARROW);
        if (job.failed()) wm::message("Files", "Copying failed (card full or removed?).");
        char nm[64];
        snprintf(nm, sizeof(nm), "%s", fsx::baseName(clipPath));
        if (clipCut) clipPath[0] = 0;
        refresh(nm);
        return;
      }
      updateStatus();
      invalidate(statusRect());
    }
  }
  bool onBack() override { return up(); }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    static const Icon *TI[T_COUNT] = {&ICON_UP, &ICON_NEWFOLDER, &ICON_COPY, &ICON_CUT, &ICON_PASTE, &ICON_RENAME, &ICON_TRASH};
    for (int i = 0; i < T_COUNT; i++) ui::iconButton(c, toolRect(i), *TI[i], downTool == i, toolEnabled(i));
    // Path
    Rect pr = pathRect();
    ui::field(c, pr);
    char shown[170];
    snprintf(shown, sizeof(shown), "SD:%s", cwd + strlen(fsx::root()));
    if (!cwd[strlen(fsx::root())]) strcat(shown, "/");
    c.textAligned(Rect(pr.x + 8, pr.y, pr.w - 16, pr.h), shown, font_ui, cur.text, ALIGN_LEFT);
    // List
    Rect l = listRect();
    ui::field(c, l);
    Rect old = c.clip();
    c.setClip(old.intersect(Rect(c.originX() + l.x + 2, c.originY() + l.y + 2, l.w - 4, l.h - 4)));
    if (!ok) {
      c.icon(l.x + l.w / 2 - 18, l.y + 30, ICON_FOLDER, 3, true);
      c.textAligned(Rect(l.x, l.y + 74, l.w, 24), "No SD card", font_ui_b, cur.textDim);
      c.textAligned(Rect(l.x, l.y + 98, l.w, 24), "Insert a FAT32 card and restart.", font_ui, cur.textDim);
    } else if (items.empty())
      c.textAligned(Rect(l.x, l.y + 20, l.w, 24), "This folder is empty", font_ui, cur.textDim);
    for (int i = scroll; i < (int)items.size() && i < scroll + visibleRows() + 1; i++) {
      Rect r = rowRect(i);
      bool hl = i == sel;
      if (hl) {
        if (cur.flat) c.fillRoundRect(r.x, r.y, r.w, r.h, 6, cur.select);
        else c.fillRect(r, cur.select);
      }
      uint16_t fg = hl ? cur.selectText : cur.text;
      c.icon(r.x + 4, r.y + 3, iconFor(items[i]), 2);
      char sz[16] = "";
      if (!items[i].dir) fsx::sizeText(items[i].size, sz, sizeof(sz));
      int sw = Canvas::textWidth(sz, font_ui);
      Rect nameClip(c.originX() + r.x + 34, c.originY() + r.y, r.w - 44 - sw, r.h);
      Rect o2 = c.clip();
      c.setClip(o2.intersect(nameClip));
      c.textAligned(Rect(r.x + 34, r.y, 1000, r.h), items[i].name, font_ui, fg, ALIGN_LEFT);
      c.setClip(o2);
      if (sz[0]) c.textAligned(Rect(r.x, r.y, r.w - 6, r.h), sz, font_ui, hl ? cur.selectText : cur.textDim, ALIGN_RIGHT);
    }
    c.setClip(old);
    // Scrollbar
    if (maxScroll() > 0) {
      Rect sb = scrollbar();
      c.fillRect(sb, cur.flat ? cur.shadow : cur.light);
      Rect th = thumb();
      if (cur.flat) c.fillRoundRect(th.x + 2, th.y, th.w - 4, th.h, 5, cur.light);
      else ui::panel(c, th);
    }
    // Status bar
    Rect st = statusRect();
    if (!cur.flat) ui::bevel(c, Rect(st.x + 4, st.y + 2, st.w - 8, st.h - 4), false, false);
    c.textAligned(Rect(st.x + 10, st.y, st.w - 20, st.h), status, font_ui, cur.text, ALIGN_LEFT);
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    // Toolbar
    int tool = -1;
    for (int i = 0; i < T_COUNT; i++)
      if (toolRect(i).contains(x, y)) tool = i;
    if (e.type == EV_DOWN && e.button == BTN_LEFT && tool >= 0) {
      if (toolEnabled(tool)) {
        downTool = tool;
        invalidate(toolRect(tool));
      }
      return;
    }
    if (downTool >= 0) {
      if (e.type == EV_UP) {
        int t = downTool;
        downTool = -1;
        invalidate(toolRect(t));
        if (tool == t) action(t);
      }
      return;
    }
    // Scrollbar
    Rect sb = scrollbar();
    if (e.type == EV_DOWN && e.button == BTN_LEFT && maxScroll() > 0 && sb.contains(x, y)) {
      Rect th = thumb();
      dragThumb = true;
      dragOff = th.contains(x, y) ? y - th.y : th.h / 2;
    }
    if (dragThumb) {
      Rect th = thumb();
      int span = sb.h - th.h;
      int ns = span > 0 ? (y - dragOff - sb.y) * maxScroll() / span : 0;
      ns = ns < 0 ? 0 : ns > maxScroll() ? maxScroll() : ns;
      if (ns != scroll) {
        scroll = ns;
        invalidate(listRect());
      }
      if (e.type == EV_UP) dragThumb = false;
      return;
    }
    if (e.type == EV_WHEEL) {
      int ns = scroll - e.wheel * 3;
      ns = ns < 0 ? 0 : ns > maxScroll() ? maxScroll() : ns;
      if (ns != scroll) {
        scroll = ns;
        invalidate(listRect());
      }
      return;
    }
    // List
    if (e.type == EV_DOWN && listRect().contains(x, y)) {
      int i = scroll + (y - listRect().y - 2) / ROW_H;
      if (i >= (int)items.size()) i = -1;
      uint32_t now = plat::millis();
      bool again = i >= 0 && i == lastClickIdx && now - lastClick < 450;
      bool tapSelected = e.touch && i >= 0 && i == sel;
      if (i != sel) {
        sel = i;
        invalidate(listRect());
        invalidate(Rect(0, 0, clientW(), 40));   // toolbar enable state
      }
      lastClick = now;
      lastClickIdx = i;
      if (e.button == BTN_LEFT && (again || tapSelected)) {
        lastClickIdx = -1;
        openItem(i);
      } else if (e.button == BTN_RIGHT)
        contextMenu(x, y);
    }
  }
};

App *create_files() { return new FilesApp(); }
