// RetroDesk – Sheet: a small spreadsheet (columns A–F, rows 1–40).
// A cell holds text, a number or a formula starting with "=":
//   =A1+B2*2   =(A1-A2)/2   =SUM(A1:A5)   =AVG(B1:B3)   =MIN(..)  =MAX(..)  =COUNT(..)  =ABS(x)  =SQRT(x)
// Double click (or tap a selected cell) edits it with the on-screen keyboard.
// Files are CSV (formulas are kept as text).
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/window/dialogs.h"
#include "../../core/system/fs.h"
#include "../../core/system/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <string>

using theme::cur;

static const int COLS = 6, ROWS = 40;

class SheetApp : public App {
 public:
  std::string cell[ROWS][COLS];
  double val[ROWS][COLS];
  uint8_t state[ROWS][COLS];   // 0 not computed, 1 computing, 2 number, 3 text, 4 error
  int selR = 0, selC = 0, scroll = 0, down = -1;
  uint32_t lastClick = 0;
  char path[160] = "";
  bool modified = false;
  enum { B_NEW, B_OPEN, B_SAVE, B_EDIT, B_COUNT };

  Rect btn(int i) const { return Rect(6 + i * 74, 4, 68, 32); }
  Rect formulaR() const { return Rect(6, 40, clientW() - 12, 28); }
  Rect gridR() const { return Rect(6, 72, clientW() - 12, clientH() - 78); }
  int headW() const { return 34; }
  int colW() const { return (gridR().w - headW() - 4) / COLS; }
  static const int ROW_H = 26;
  int visible() const { return (gridR().h - ROW_H - 4) / ROW_H; }
  Rect cellR(int r, int c) const {
    Rect g = gridR();
    return Rect(g.x + 2 + headW() + c * colW(), g.y + 2 + ROW_H + (r - scroll) * ROW_H, colW(), ROW_H);
  }

  // ---- formula evaluation ----------------------------------------------------------------
  const char *p = nullptr;
  bool err = false;
  void ws() {
    while (*p == ' ') p++;
  }
  bool ref(int &r, int &c) {   // A1 .. F40
    const char *q = p;
    char ch = toupper(*q);
    if (ch < 'A' || ch >= 'A' + COLS || !isdigit((unsigned char)q[1])) return false;
    c = ch - 'A';
    q++;
    r = 0;
    while (isdigit((unsigned char)*q)) r = r * 10 + (*q++ - '0');
    r--;
    if (r < 0 || r >= ROWS) return false;
    p = q;
    return true;
  }
  double cellValue(int r, int c) {
    compute(r, c);
    if (state[r][c] == 4) err = true;
    return state[r][c] == 2 ? val[r][c] : 0;
  }
  double func(const char *name) {
    // argument list: ranges (A1:B3) or expressions
    double sum = 0, mn = INFINITY, mx = -INFINITY;
    int n = 0;
    ws();
    if (*p != '(') { err = true; return 0; }
    p++;
    for (;;) {
      ws();
      const char *save = p;
      int r1, c1, r2, c2;
      if (ref(r1, c1) && *p == ':') {
        p++;
        if (!ref(r2, c2)) { err = true; return 0; }
        for (int r = (r1 < r2 ? r1 : r2); r <= (r1 < r2 ? r2 : r1); r++)
          for (int c = (c1 < c2 ? c1 : c2); c <= (c1 < c2 ? c2 : c1); c++) {
            compute(r, c);
            if (state[r][c] == 4) err = true;
            if (state[r][c] != 2) continue;
            double v = val[r][c];
            sum += v;
            mn = v < mn ? v : mn;
            mx = v > mx ? v : mx;
            n++;
          }
      } else {
        p = save;
        double v = expr();
        sum += v;
        mn = v < mn ? v : mn;
        mx = v > mx ? v : mx;
        n++;
      }
      ws();
      if (*p == ',' || *p == ';') { p++; continue; }
      if (*p == ')') { p++; break; }
      err = true;
      return 0;
    }
    if (!strcmp(name, "SUM")) return sum;
    if (!strcmp(name, "AVG") || !strcmp(name, "AVERAGE")) return n ? sum / n : 0;
    if (!strcmp(name, "MIN")) return n ? mn : 0;
    if (!strcmp(name, "MAX")) return n ? mx : 0;
    if (!strcmp(name, "COUNT")) return n;
    if (!strcmp(name, "ABS")) return fabs(sum);
    if (!strcmp(name, "SQRT")) return sum < 0 ? (err = true, 0) : sqrt(sum);
    if (!strcmp(name, "ROUND")) return round(sum);
    err = true;
    return 0;
  }
  double factor() {
    ws();
    if (*p == '-') { p++; return -factor(); }
    if (*p == '+') { p++; return factor(); }
    if (*p == '(') {
      p++;
      double v = expr();
      ws();
      if (*p == ')') p++;
      else err = true;
      return v;
    }
    if (isdigit((unsigned char)*p) || *p == '.') {
      char *end;
      double v = strtod(p, &end);
      p = end;
      return v;
    }
    int r, c;
    if (ref(r, c)) return cellValue(r, c);
    if (isalpha((unsigned char)*p)) {
      char name[12];
      int i = 0;
      while (isalpha((unsigned char)*p) && i < 11) name[i++] = toupper(*p++);
      name[i] = 0;
      return func(name);
    }
    err = true;
    return 0;
  }
  double power() {
    double v = factor();
    ws();
    while (*p == '^') {
      p++;
      v = pow(v, factor());
      ws();
    }
    return v;
  }
  double term() {
    double v = power();
    for (;;) {
      ws();
      if (*p == '*') { p++; v *= power(); }
      else if (*p == '/') {
        p++;
        double d = power();
        if (d == 0) { err = true; return 0; }
        v /= d;
      } else return v;
    }
  }
  double expr() {
    double v = term();
    for (;;) {
      ws();
      if (*p == '+') { p++; v += term(); }
      else if (*p == '-') { p++; v -= term(); }
      else return v;
    }
  }
  void compute(int r, int c) {
    uint8_t &s = state[r][c];
    if (s == 2 || s == 3 || s == 4) return;
    if (s == 1) { s = 4; return; }   // circular reference
    const std::string &t = cell[r][c];
    if (t.empty()) { s = 3; return; }
    if (t[0] == '=') {
      s = 1;
      const char *sp = p;
      bool se = err;
      p = t.c_str() + 1;
      err = false;
      double v = expr();
      ws();
      if (*p) err = true;
      bool bad = err || isnan(v) || isinf(v);
      p = sp;
      err = se;
      if (bad) s = 4;
      else { val[r][c] = v; s = 2; }
      return;
    }
    char *end;
    double v = strtod(t.c_str(), &end);
    while (*end == ' ') end++;
    if (end != t.c_str() && !*end) { val[r][c] = v; s = 2; }
    else s = 3;
  }
  void recalc() {
    memset(state, 0, sizeof(state));
    for (int r = 0; r < ROWS; r++)
      for (int c = 0; c < COLS; c++) compute(r, c);
  }
  void shown(int r, int c, char *out, size_t n) {
    if (state[r][c] == 2) {
      snprintf(out, n, "%.10g", val[r][c]);
      if (strlen(out) > 10) snprintf(out, n, "%.4g", val[r][c]);
    } else if (state[r][c] == 4) snprintf(out, n, "#ERR");
    else snprintf(out, n, "%s", cell[r][c].c_str());
  }

  // ---- files -------------------------------------------------------------------------------
  bool saveCsv(const char *pth) {
    FILE *f = fopen(pth, "wb");
    if (!f) return false;
    int lastRow = -1;
    for (int r = 0; r < ROWS; r++)
      for (int c = 0; c < COLS; c++)
        if (!cell[r][c].empty()) lastRow = r;
    for (int r = 0; r <= lastRow; r++) {
      for (int c = 0; c < COLS; c++) {
        const std::string &t = cell[r][c];
        bool q = t.find_first_of(",\"\n") != std::string::npos;
        if (q) {
          fputc('"', f);
          for (char ch : t) {
            if (ch == '"') fputc('"', f);
            fputc(ch, f);
          }
          fputc('"', f);
        } else
          fputs(t.c_str(), f);
        if (c < COLS - 1) fputc(',', f);
      }
      fputc('\n', f);
    }
    fclose(f);
    snprintf(path, sizeof(path), "%s", pth);
    modified = false;
    setTitle(fsx::baseName(pth));
    return true;
  }
  bool loadCsv(const char *pth) {
    FILE *f = fopen(pth, "rb");
    if (!f) return false;
    for (auto &row : cell)
      for (auto &x : row) x.clear();
    int r = 0, c = 0, ch;
    bool inQ = false;
    std::string curCell;
    while ((ch = fgetc(f)) != EOF && r < ROWS) {
      if (inQ) {
        if (ch == '"') {
          int nx = fgetc(f);
          if (nx == '"') curCell += '"';
          else {
            inQ = false;
            if (nx != EOF) ungetc(nx, f);
          }
        } else
          curCell += (char)ch;
      } else if (ch == '"')
        inQ = true;
      else if (ch == ',' || ch == ';') {
        if (c < COLS) cell[r][c] = curCell;
        curCell.clear();
        c++;
      } else if (ch == '\n') {
        if (c < COLS) cell[r][c] = curCell;
        curCell.clear();
        c = 0;
        r++;
      } else if (ch != '\r')
        curCell += (char)ch;
    }
    if (r < ROWS && c < COLS && !curCell.empty()) cell[r][c] = curCell;
    fclose(f);
    snprintf(path, sizeof(path), "%s", pth);
    modified = false;
    setTitle(fsx::baseName(pth));
    recalc();
    invalidate();
    return true;
  }

  void edit() {
    char label[32];
    snprintf(label, sizeof(label), "Cell %c%d:", 'A' + selC, selR + 1);
    int wid = win->id, r = selR, c = selC;
    dialogs::prompt("Edit cell", label, cell[r][c].c_str(), [wid, r, c](const char *t) {
      Window *w = wm::findWindow(wid);
      if (!w) return;
      SheetApp *s = (SheetApp *)w->app;
      s->cell[r][c] = t;
      s->modified = true;
      s->recalc();
      if (s->selR < ROWS - 1 && s->selR == r && s->selC == c) s->selR++;   // like Enter: next row
      s->invalidate();
    });
  }

  void action(int b) {
    int wid = win->id;
    char dir[160];
    fsx::join(dir, sizeof(dir), fsx::root(), "Documents");
    if (b == B_NEW) {
      for (auto &row : cell)
        for (auto &x : row) x.clear();
      path[0] = 0;
      setTitle("Sheet");
      recalc();
      invalidate();
    } else if (b == B_OPEN)
      dialogs::openFile("Open sheet", dir, "csv", [wid](const char *pth) {
        Window *w = wm::findWindow(wid);
        if (w && !((SheetApp *)w->app)->loadCsv(pth)) wm::message("Sheet", "Could not open the file.");
      });
    else if (b == B_SAVE) {
      if (path[0]) saveCsv(path);
      else
        dialogs::saveFile("Save sheet", dir, "sheet", "csv", [wid](const char *pth) {
          Window *w = wm::findWindow(wid);
          if (w && !((SheetApp *)w->app)->saveCsv(pth)) wm::message("Sheet", "Could not save (is there an SD card?).");
        });
    } else if (b == B_EDIT)
      edit();
  }

  void onOpen() override {
    // A small example so the formulas are visible right away
    const char *demo[5][3] = {{"Item", "Price", "Qty"}, {"Coffee", "12.5", "2"}, {"Bread", "6", "1"}, {"Milk", "4.2", "3"}, {"Total", "=SUM(B2:B4)", "=SUM(C2:C4)"}};
    for (int r = 0; r < 5; r++)
      for (int c = 0; c < 3; c++) cell[r][c] = demo[r][c];
    cell[0][3] = "Cost";
    for (int r = 1; r < 4; r++) cell[r][3] = "=B" + std::to_string(r + 1) + "*C" + std::to_string(r + 1);
    cell[4][3] = "=SUM(D2:D4)";
    cell[0][3] = "Cost";
    recalc();
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    static const char *L[B_COUNT] = {"New", "Open", "Save", "Edit"};
    for (int i = 0; i < B_COUNT; i++) ui::button(c, btn(i), L[i], down == i);
    Rect fr = formulaR();
    ui::field(c, fr);
    char ref_[16];
    snprintf(ref_, sizeof(ref_), "%c%d", 'A' + selC, selR + 1);
    c.textAligned(Rect(fr.x + 8, fr.y, 40, fr.h), ref_, font_ui_b, cur.text, ALIGN_LEFT);
    c.textAligned(Rect(fr.x + 52, fr.y, fr.w - 60, fr.h), cell[selR][selC].c_str(), font_ui, cur.text, ALIGN_LEFT);
    Rect g = gridR();
    ui::field(c, g);
    Rect old = c.clip();
    c.setClip(old.intersect(Rect(c.originX() + g.x + 2, c.originY() + g.y + 2, g.w - 4, g.h - 4)));
    uint16_t head = cur.flat ? cur.light : cur.face, line = cur.flat ? cur.light : hex565(0xC0C0C0);
    // Column headers
    c.fillRect(g.x + 2, g.y + 2, g.w - 4, ROW_H, head);
    for (int col = 0; col < COLS; col++) {
      Rect hr = cellR(0, col);
      char h[2] = {(char)('A' + col), 0};
      c.textAligned(Rect(hr.x, g.y + 2, hr.w, ROW_H), h, font_ui_b, cur.text);
    }
    for (int r = scroll; r < ROWS && r <= scroll + visible(); r++) {
      Rect rr = cellR(r, 0);
      c.fillRect(g.x + 2, rr.y, headW(), ROW_H, head);
      char h[12];
      snprintf(h, sizeof(h), "%d", r + 1);
      c.textAligned(Rect(g.x + 2, rr.y, headW(), ROW_H), h, font_ui, cur.text);
      for (int col = 0; col < COLS; col++) {
        Rect cr = cellR(r, col);
        bool sel = r == selR && col == selC;
        c.rect(cr.x - 1, cr.y - 1, cr.w + 1, cr.h + 1, line);
        char t[48];
        shown(r, col, t, sizeof(t));
        Rect o2 = c.clip();
        c.setClip(o2.intersect(Rect(c.originX() + cr.x + 2, c.originY() + cr.y, cr.w - 4, cr.h)));
        c.textAligned(Rect(cr.x + 4, cr.y, cr.w - 8, cr.h), t, font_ui, state[r][col] == 4 ? hex565(0xD02020) : (cur.flat ? cur.text : 0),
                      state[r][col] == 2 ? ALIGN_RIGHT : ALIGN_LEFT);
        c.setClip(o2);
        if (sel) {
          c.rect(cr.x - 1, cr.y - 1, cr.w + 1, cr.h + 1, cur.accent);
          c.rect(cr.x, cr.y, cr.w - 1, cr.h - 1, cur.accent);
        }
      }
    }
    c.setClip(old);
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    int hit = -1;
    for (int i = 0; i < B_COUNT; i++)
      if (btn(i).contains(x, y)) hit = i;
    if (e.type == EV_DOWN && e.button == BTN_LEFT && hit >= 0) {
      down = hit;
      invalidate(Rect(0, 0, clientW(), 38));
      return;
    }
    if (down >= 0) {
      if (e.type == EV_UP) {
        int d = down;
        down = -1;
        invalidate(Rect(0, 0, clientW(), 38));
        if (hit == d) action(d);
      }
      return;
    }
    if (e.type == EV_WHEEL) {
      int m = ROWS - visible();
      scroll -= e.wheel * 3;
      if (scroll > m) scroll = m;
      if (scroll < 0) scroll = 0;
      invalidate(gridR());
      return;
    }
    if (e.type == EV_DOWN && gridR().contains(x, y)) {
      Rect g = gridR();
      int col = (x - g.x - 2 - headW()) / colW();
      int r = scroll + (y - g.y - 2 - ROW_H) / ROW_H;
      if (col < 0 || col >= COLS || r < scroll || r >= ROWS || y < g.y + 2 + ROW_H) return;
      uint32_t now = plat::millis();
      bool again = r == selR && col == selC && (now - lastClick < 450 || e.touch);
      lastClick = now;
      selR = r;
      selC = col;
      invalidate();
      if (again && e.button == BTN_LEFT) edit();
    }
  }
};

App *create_sheet() { return new SheetApp(); }
