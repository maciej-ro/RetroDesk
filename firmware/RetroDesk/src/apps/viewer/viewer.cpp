// RetroDesk – text viewer (read-only, word-wrapped). Opens text files from Files until
// Text Edit exists. Reads at most 32 KB.
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/system/fs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

using theme::cur;

class ViewerApp : public App {
 public:
  char path[160] = "";
  char *text = nullptr;
  size_t len = 0;
  bool truncated = false;
  std::vector<uint32_t> lines;   // start offset of every displayed line
  int scroll = 0, wrapW = 0;
  bool dragThumb = false;
  int dragOff = 0;
  static const int LINE_H = 24;

  Rect area() const { return Rect(4, 4, clientW() - 8, clientH() - 8); }
  Rect scrollbar() const { return Rect(area().right() - 16, area().y + 2, 14, area().h - 4); }
  int visible() const { return (area().h - 12) / LINE_H; }
  int maxScroll() const { return (int)lines.size() > visible() ? (int)lines.size() - visible() : 0; }
  Rect thumb() const {
    Rect sb = scrollbar();
    int n = lines.size(), v = visible();
    if (n <= v) return Rect();
    int th = sb.h * v / n;
    if (th < 24) th = 24;
    return Rect(sb.x, sb.y + (sb.h - th) * scroll / maxScroll(), sb.w, th);
  }

  void load(const char *p) {
    snprintf(path, sizeof(path), "%s", p);
    setTitle(fsx::baseName(p));
    FILE *f = fopen(p, "rb");
    if (!f) return;
    const size_t MAX = 32 * 1024;
    text = (char *)malloc(MAX + 1);
    if (text) {
      len = fread(text, 1, MAX, f);
      truncated = !feof(f) && fgetc(f) != EOF;
      text[len] = 0;
      for (size_t i = 0; i < len; i++)
        if (text[i] == '\r' || text[i] == '\t' || text[i] == 0) text[i] = text[i] == '\t' ? ' ' : (text[i] ? ' ' : '?');
    }
    fclose(f);
    wrap();
  }

  // Break the text into lines that fit the width (at spaces when possible)
  void wrap() {
    lines.clear();
    wrapW = area().w - 36;
    if (!text) return;
    size_t i = 0;
    while (i < len) {
      lines.push_back(i);
      size_t j = i, lastSpace = 0;
      int w = 0;
      while (j < len && text[j] != '\n' && j - i < 190) {
        const char *p = text + j;
        uint32_t cp = utf8_next(p);
        const Glyph *g = font_find(font_ui, cp);
        w += g ? g->adv : 8;
        if (w > wrapW) break;
        if (text[j] == ' ') lastSpace = j;
        j = p - text;
      }
      if (j < len && text[j] != '\n' && lastSpace > i) j = lastSpace + 1;   // wrap at a space
      if (j == i) j = i + 1;
      i = (j < len && text[j] == '\n') ? j + 1 : j;
    }
  }

  ~ViewerApp() { free(text); }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    Rect a = area();
    ui::field(c, a);
    Rect old = c.clip();
    c.setClip(old.intersect(Rect(c.originX() + a.x + 3, c.originY() + a.y + 3, a.w - 22, a.h - 6)));
    if (!text) c.text(a.x + 10, a.y + 8, "Could not open the file.", font_ui, cur.textDim);
    for (int i = scroll; i < (int)lines.size() && i <= scroll + visible(); i++) {
      uint32_t st = lines[i], en = i + 1 < (int)lines.size() ? lines[i + 1] : len;
      char buf[200];
      int n = en - st < sizeof(buf) - 1 ? en - st : sizeof(buf) - 1;
      memcpy(buf, text + st, n);
      buf[n] = 0;
      if (n && buf[n - 1] == '\n') buf[n - 1] = 0;
      c.text(a.x + 10, a.y + 6 + (i - scroll) * LINE_H, buf, font_ui, cur.text);
    }
    if (truncated && scroll + visible() >= (int)lines.size())
      c.text(a.x + 10, a.y + 6 + ((int)lines.size() - scroll) * LINE_H, "… (only the first 32 KB are shown)", font_ui, cur.textDim);
    c.setClip(old);
    if (maxScroll() > 0) {
      Rect sb = scrollbar();
      c.fillRect(sb, cur.flat ? cur.shadow : cur.light);
      Rect th = thumb();
      if (cur.flat) c.fillRoundRect(th.x + 2, th.y, th.w - 4, th.h, 5, cur.light);
      else ui::panel(c, th);
    }
  }

  void setScroll(int ns) {
    ns = ns < 0 ? 0 : ns > maxScroll() ? maxScroll() : ns;
    if (ns != scroll) {
      scroll = ns;
      invalidate();
    }
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    static int touchY = -1, touchScroll = 0;
    if (e.type == EV_WHEEL) setScroll(scroll - e.wheel * 3);
    Rect sb = scrollbar();
    if (e.type == EV_DOWN && maxScroll() > 0 && sb.contains(x, y)) {
      Rect th = thumb();
      dragThumb = true;
      dragOff = th.contains(x, y) ? y - th.y : th.h / 2;
    } else if (e.type == EV_DOWN && e.touch) {   // finger drag scrolls the text
      touchY = y;
      touchScroll = scroll;
    }
    if (dragThumb && (e.type == EV_MOVE || e.type == EV_DOWN)) {
      Rect th = thumb();
      int span = sb.h - th.h;
      setScroll(span > 0 ? (y - dragOff - sb.y) * maxScroll() / span : 0);
    } else if (touchY >= 0 && e.type == EV_MOVE)
      setScroll(touchScroll + (touchY - y) / LINE_H);
    if (e.type == EV_UP) {
      dragThumb = false;
      touchY = -1;
    }
  }
};

static App *create_viewer() { return new ViewerApp(); }
static const AppInfo VIEWER_INFO = {"viewer", "Viewer", GROUP_HIDDEN, &ICON_TEXT, create_viewer, 420, 340, false, false};

void viewer_open(const char *path) {
  Window *w = wm::open(&VIEWER_INFO);
  if (w) ((ViewerApp *)w->app)->load(path);
}
