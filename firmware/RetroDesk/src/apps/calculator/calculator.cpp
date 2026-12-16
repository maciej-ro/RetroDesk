// RetroDesk – Calculator (classic four-function calculator with %, ± and backspace)
#include "../../core/window/app.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>

class CalculatorApp : public App {
  static const int COLS = 4, ROWS = 5, N = COLS * ROWS;
  const char *labels[N] = {"C", "±", "%", "÷", "7", "8", "9", "×", "4", "5", "6", "–", "1", "2", "3", "+", "0", ".", "←", "="};

  char entry[24] = "0";     // number being typed / shown
  double acc = 0;           // left operand
  char op = 0;              // pending operation: + - * /
  bool fresh = true;        // next digit starts a new number
  bool error = false;
  char history[48] = "";    // small line above the display, e.g. "12 +"
  int pressed = -1;

  Rect display() const { return Rect(10, 10, clientW() - 20, 72); }
  Rect key(int i) const {
    int gx = 10, gy = 92, gap = 6;
    int bw = (clientW() - 2 * gx - (COLS - 1) * gap) / COLS;
    int bh = (clientH() - gy - 10 - (ROWS - 1) * gap) / ROWS;
    return Rect(gx + (i % COLS) * (bw + gap), gy + (i / COLS) * (bh + gap), bw, bh);
  }

  static void format(double v, char *out, size_t n) {
    if (isnan(v) || isinf(v)) {
      snprintf(out, n, "Error");
      return;
    }
    // Up to 12 significant digits, without trailing zeros
    snprintf(out, n, "%.12g", v);
    if (strlen(out) > 14) snprintf(out, n, "%.6e", v);
  }
  double value() const { return atof(entry); }

  void apply() {
    double b = value();
    switch (op) {
      case '+': acc += b; break;
      case '-': acc -= b; break;
      case '*': acc *= b; break;
      case '/':
        if (b == 0) { error = true; break; }
        acc /= b;
        break;
      default: acc = b;
    }
  }

  void press(int i) {
    const char *l = labels[i];
    if (error && strcmp(l, "C")) return;   // after an error only C works
    if (l[0] >= '0' && l[0] <= '9') {
      if (fresh || !strcmp(entry, "0")) entry[0] = 0;
      fresh = false;
      if (strlen(entry) < 14) strncat(entry, l, 1);
    } else if (!strcmp(l, ".")) {
      if (fresh) { strcpy(entry, "0"); fresh = false; }
      if (!strchr(entry, '.') && strlen(entry) < 14) strcat(entry, ".");
    } else if (!strcmp(l, "C")) {
      strcpy(entry, "0");
      acc = 0;
      op = 0;
      fresh = true;
      error = false;
      history[0] = 0;
    } else if (!strcmp(l, "←")) {
      if (!fresh) {
        size_t n = strlen(entry);
        if (n > 1) entry[n - 1] = 0;
        else strcpy(entry, "0");
      }
    } else if (!strcmp(l, "±")) {
      if (entry[0] == '-') memmove(entry, entry + 1, strlen(entry));
      else if (strcmp(entry, "0")) {
        memmove(entry + 1, entry, strlen(entry) + 1);
        entry[0] = '-';
      }
    } else if (!strcmp(l, "%")) {
      double v = op ? acc * value() / 100 : value() / 100;   // 200 + 10% = 220
      format(v, entry, sizeof(entry));
      fresh = true;
    } else {   // operators and =
      char o = !strcmp(l, "+") ? '+' : !strcmp(l, "–") ? '-' : !strcmp(l, "×") ? '*' : !strcmp(l, "÷") ? '/' : '=';
      if (!fresh || o == '=') apply();
      if (error) {
        strcpy(entry, "Error");
        history[0] = 0;
        return;
      }
      format(acc, entry, sizeof(entry));
      fresh = true;
      if (o == '=') {
        op = 0;
        history[0] = 0;
      } else {
        op = o;
        const char *sym = o == '+' ? "+" : o == '-' ? "–" : o == '*' ? "×" : "÷";
        snprintf(history, sizeof(history), "%s %s", entry, sym);
      }
    }
  }

 public:
  void onDraw(Canvas &c, const Rect &s) override {
    using theme::cur;
    c.fillRect(s, cur.face);
    Rect d = display();
    // LCD-style display
    uint16_t lcd = cur.flat ? cur.field : hex565(0xC8D8B0);
    uint16_t ink = cur.flat ? cur.text : hex565(0x1C2A10);
    if (cur.flat) c.fillRoundRect(d.x, d.y, d.w, d.h, 8, lcd);
    else {
      c.fillRect(d, lcd);
      ui::bevel(c, d, false);
    }
    c.textAligned(Rect(d.x + 8, d.y + 4, d.w - 16, 20), history, font_ui, cur.flat ? cur.textDim : hex565(0x55663F), ALIGN_RIGHT);
    c.textAligned(Rect(d.x + 8, d.y + 26, d.w - 16, 42), entry, font_big, ink, ALIGN_RIGHT);
    for (int i = 0; i < N; i++) {
      Rect r = key(i);
      bool isOp = (i % COLS) == 3;
      if (cur.flat && isOp) {
        c.fillRoundRect(r.x, r.y, r.w, r.h, cur.radius, pressed == i ? theme::darken(cur.accent, 60) : cur.accent);
        c.textAligned(r, labels[i], font_ui_b, 0xFFFF);
      } else {
        ui::button(c, r, labels[i], pressed == i);
        if (!cur.flat && isOp) {   // red operator labels, like old calculators
          int d2 = pressed == i ? 1 : 0;
          c.fillRect(r.x + 4, r.y + 4, r.w - 8, r.h - 8, cur.face);
          c.textAligned(Rect(r.x + d2, r.y + d2, r.w, r.h), labels[i], font_ui_b, hex565(0xB01818));
        }
      }
    }
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    int hit = -1;
    for (int i = 0; i < N; i++)
      if (key(i).contains(x, y)) hit = i;
    if (e.type == EV_DOWN && e.button == BTN_LEFT && hit >= 0) {
      pressed = hit;
      invalidate(key(hit));
    } else if (e.type == EV_UP && pressed >= 0) {
      int p = pressed;
      pressed = -1;
      invalidate(key(p));
      if (p == hit) {
        press(p);
        invalidate(display());
      }
    }
  }
};

App *create_calculator() { return new CalculatorApp(); }
