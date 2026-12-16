// RetroDesk – on-screen keyboard
#include "keyboard.h"
#include "../audio/sound.h"
#include "theme.h"
#include <string.h>
#include <stdio.h>

using theme::cur;

// Rows are 10 units wide
#define K(a, b) {a, b, 0, 1}
static const OnScreenKeyboard::Key DIGITS[] = {K("1", "!"), K("2", "@"), K("3", "#"), K("4", "$"), K("5", "%"), K("6", "^"), K("7", "&"), K("8", "*"), K("9", "("), K("0", ")")};
static const OnScreenKeyboard::Key ROW1[] = {K("q", "Q"), K("w", "W"), K("e", "E"), K("r", "R"), K("t", "T"), K("y", "Y"), K("u", "U"), K("i", "I"), K("o", "O"), K("p", "P")};
static const OnScreenKeyboard::Key ROW2[] = {K("a", "A"), K("s", "S"), K("d", "D"), K("f", "F"), K("g", "G"), K("h", "H"), K("j", "J"), K("k", "K"), K("l", "L"), {"←", "←", 1, 1}};
static const OnScreenKeyboard::Key ROW3[] = {{"aA", "aA", 2, 1}, K("z", "Z"), K("x", "X"), K("c", "C"), K("v", "V"), K("b", "B"), K("n", "N"), K("m", "M"), K(".", ","), K("-", "_")};
static const OnScreenKeyboard::Key ROW4[] = {{"#+=", "#+=", 3, 2}, {"ĄĘ", "ĄĘ", 4, 2}, {" ", " ", 5, 4}, K("@", "@"), K("/", ":")};
static const OnScreenKeyboard::Key ROW4E[] = {{"#+=", "#+=", 3, 2}, {"ĄĘ", "ĄĘ", 4, 1}, {" ", " ", 5, 4}, K("/", ":"), {"Enter", "Enter", 6, 2}};
static const OnScreenKeyboard::Key PL1[] = {K("ą", "Ą"), K("ć", "Ć"), K("ę", "Ę"), K("ł", "Ł"), K("ń", "Ń"), K("ó", "Ó"), K("ś", "Ś"), K("ź", "Ź"), K("ż", "Ż"), K("'", "\"")};
static const OnScreenKeyboard::Key SYM1[] = {K("!", "!"), K("@", "@"), K("#", "#"), K("$", "$"), K("%", "%"), K("^", "^"), K("&", "&"), K("*", "*"), K("(", "("), K(")", ")")};
static const OnScreenKeyboard::Key SYM2[] = {K("-", "-"), K("_", "_"), K("=", "="), K("+", "+"), K("[", "["), K("]", "]"), K(";", ";"), K(":", ":"), K("'", "'"), {"←", "←", 1, 1}};
static const OnScreenKeyboard::Key SYM3[] = {K("\"", "\""), K(",", ","), K("<", "<"), K(">", ">"), K("/", "/"), K("?", "?"), K("\\", "\\"), K("|", "|"), K("~", "~"), K("`", "`")};
#undef K

const OnScreenKeyboard::Key *OnScreenKeyboard::row(int r, int &n) const {
  n = 10;
  switch (r) {
    case 0: return mode == POLISH ? PL1 : DIGITS;
    case 1: return mode == SYMBOLS ? SYM1 : ROW1;
    case 2: return mode == SYMBOLS ? SYM2 : ROW2;
    case 3: return mode == SYMBOLS ? SYM3 : ROW3;
    default: n = 5; return enterKey ? ROW4E : ROW4;
  }
}

void OnScreenKeyboard::layout(const Rect &a) { box = a; }

Rect OnScreenKeyboard::keyRect(int r, int c) const {
  int n;
  const Key *k = row(r, n);
  int rowH = box.h / 5, unit = box.w / 10;
  int x = box.x;
  for (int i = 0; i < c; i++) x += k[i].span * unit;
  return Rect(x + 2, box.y + r * rowH + 2, k[c].span * unit - 4, rowH - 4);
}

int OnScreenKeyboard::hit(int x, int y, int &r, int &c) const {
  for (r = 0; r < 5; r++) {
    int n;
    row(r, n);
    for (c = 0; c < n; c++)
      if (keyRect(r, c).inset(-2).contains(x, y)) return 1;
  }
  return 0;
}

void OnScreenKeyboard::draw(Canvas &c) {
  for (int r = 0; r < 5; r++) {
    int n;
    const Key *k = row(r, n);
    for (int i = 0; i < n; i++) {
      Rect kr = keyRect(r, i);
      if (!kr.overlaps(Rect(c.clip().x - c.originX(), c.clip().y - c.originY(), c.clip().w, c.clip().h))) continue;
      bool pressed = (downR == r && downC == i) || (k[i].kind == 2 && shift) || (k[i].kind == 3 && mode == SYMBOLS) || (k[i].kind == 4 && mode == POLISH);
      const char *lbl = shift ? k[i].up : k[i].lo;
      if (k[i].kind == 5) lbl = "space";
      ui::button(c, kr, lbl, pressed, true, k[i].kind == 6);
    }
  }
}

OnScreenKeyboard::Result OnScreenKeyboard::key(const InputEvent &e, int x, int y, char out[8]) {
  out[0] = 0;
  int r, c;
  bool in = hit(x, y, r, c);
  if (e.type == EV_DOWN && e.button == BTN_LEFT) {
    if (in) {
      downR = r;
      downC = c;
      return CHANGED;
    }
    return NONE;
  }
  if (e.type != EV_UP || downR < 0) return NONE;
  int dr = downR, dc = downC;
  downR = downC = -1;
  if (!in || r != dr || c != dc) return CHANGED;   // released elsewhere: just repaint
  int n;
  const Key &k = row(r, n)[c];
  snd::play(snd::S_KEY);   // a soft tick for every key
  switch (k.kind) {
    case 0:
    case 5: {
      const char *s = k.kind == 5 ? " " : (shift ? k.up : k.lo);
      snprintf(out, 8, "%s", s);
      if (shift && mode != SYMBOLS) shift = false;   // one shifted character
      return CHAR;
    }
    case 1: return BACKSPACE;
    case 2: shift = !shift; return CHANGED;
    case 3: mode = mode == SYMBOLS ? LETTERS : SYMBOLS; shift = false; return CHANGED;
    case 4: mode = mode == POLISH ? LETTERS : POLISH; return CHANGED;
    case 6: return ENTER;
  }
  return NONE;
}

OnScreenKeyboard::Result OnScreenKeyboard::mouse(const InputEvent &e, int x, int y, char *text, size_t cap) {
  char s[8];
  Result r = key(e, x, y, s);
  if (r == CHAR) {
    if (strlen(text) + strlen(s) < cap) strcat(text, s);
    return CHANGED;
  }
  if (r == BACKSPACE) {   // remove one UTF-8 character
    size_t l = strlen(text);
    while (l > 0) {
      l--;
      if (((uint8_t)text[l] & 0xC0) != 0x80) break;
    }
    text[l] = 0;
    return CHANGED;
  }
  return r;
}
