// RetroDesk – on-screen keyboard (letters, Polish letters, symbols). Used by text dialogs
// and later by Text Edit. Draw it into a rectangle and feed it mouse events.
#pragma once
#include <stddef.h>
#include "../gfx/canvas.h"
#include "../input/input.h"

class OnScreenKeyboard {
 public:
  enum Result { NONE, CHANGED, ENTER, CHAR, BACKSPACE };
  void layout(const Rect &area);                 // client coordinates of the keyboard
  void draw(Canvas &c);
  // Mouse event (client coordinates). Edits `text` (UTF-8, max `cap` bytes incl. 0).
  Result mouse(const InputEvent &e, int x, int y, char *text, size_t cap);
  // Lower level: report the key instead of editing a buffer. CHAR -> `out` holds the UTF-8 text.
  Result key(const InputEvent &e, int x, int y, char out[8]);
  bool enterKey = false;   // show an Enter key (multi-line editors) instead of "/"
  Rect area() const { return box; }
  Rect keyRect(int row, int col) const;          // area to repaint after a press

  struct Key {
    const char *lo, *up;   // output for normal / shift
    uint8_t kind;          // 0 char, 1 backspace, 2 shift, 3 symbols, 4 polish, 5 space, 6 enter
    uint8_t span;          // width in units (a row is 10 units)
  };

 private:
  enum Mode { LETTERS, POLISH, SYMBOLS };
  const Key *row(int r, int &n) const;
  int hit(int x, int y, int &row, int &col) const;
  Rect box;
  Mode mode = LETTERS;
  bool shift = false;
  int downR = -1, downC = -1;
};
