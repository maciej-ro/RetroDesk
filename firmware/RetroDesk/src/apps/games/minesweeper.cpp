// RetroDesk – Minesweeper (9x9, 10 mines). Left click opens, right click puts a flag.
// On the touch screen use the flag button to switch between opening and flagging.
#include "../../core/window/app.h"
#include "../../core/audio/sound.h"
#include "../../core/system/platform.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

using theme::cur;

class MinesApp : public App {
  static const int N = 9, MINES = 10, CELL = 32;
  uint8_t mine[N][N], open_[N][N], flag[N][N], cnt[N][N];
  bool started = false, lost = false, won = false, flagMode = false;
  int pressR = -1, pressC = -1, faceDown = 0, boomR = -1, boomC = -1;
  uint32_t t0 = 0, secs = 0;

  Rect board() const { return Rect((clientW() - N * CELL) / 2, 52, N * CELL, N * CELL); }
  Rect face() const { return Rect(clientW() / 2 - 20, 6, 40, 40); }
  Rect flagBtn() const { return Rect(clientW() - 58, 8, 50, 36); }
  Rect cellR(int r, int c) const { return Rect(board().x + c * CELL, board().y + r * CELL, CELL, CELL); }

  void reset() {
    memset(mine, 0, sizeof(mine));
    memset(open_, 0, sizeof(open_));
    memset(flag, 0, sizeof(flag));
    started = lost = won = false;
    boomR = boomC = -1;
    secs = 0;
    invalidate();
  }
  void place(int sr, int sc) {   // first click is never a mine
    srand(plat::millis());
    int n = 0;
    while (n < MINES) {
      int r = rand() % N, c = rand() % N;
      if (mine[r][c] || (abs(r - sr) <= 1 && abs(c - sc) <= 1)) continue;
      mine[r][c] = 1;
      n++;
    }
    for (int r = 0; r < N; r++)
      for (int c = 0; c < N; c++) {
        int k = 0;
        for (int dr = -1; dr <= 1; dr++)
          for (int dc = -1; dc <= 1; dc++) {
            int rr = r + dr, cc = c + dc;
            if (rr >= 0 && cc >= 0 && rr < N && cc < N) k += mine[rr][cc];
          }
        cnt[r][c] = k;
      }
    started = true;
    t0 = plat::millis();
  }
  void reveal(int r, int c) {
    if (r < 0 || c < 0 || r >= N || c >= N || open_[r][c] || flag[r][c]) return;
    open_[r][c] = 1;
    if (!mine[r][c] && cnt[r][c] == 0)
      for (int dr = -1; dr <= 1; dr++)
        for (int dc = -1; dc <= 1; dc++) reveal(r + dr, c + dc);
  }
  void checkWin() {
    int closed = 0;
    for (int r = 0; r < N; r++)
      for (int c = 0; c < N; c++) closed += !open_[r][c];
    if (closed == MINES) {
      won = true;
      for (int r = 0; r < N; r++)
        for (int c = 0; c < N; c++)
          if (mine[r][c]) flag[r][c] = 1;
    }
  }
  void digits(Canvas &c, int x, int y, int v) {
    char b[8];
    snprintf(b, sizeof(b), "%03d", v < 0 ? 0 : v > 999 ? 999 : v);
    c.fillRect(x, y, 58, 34, 0x0000);
    c.textAligned(Rect(x, y, 58, 34), b, font_mono, hex565(0xFF2020));
  }

 public:
  void onOpen() override { reset(); }
  uint16_t tickInterval() override { return 500; }
  void onTick(uint32_t now) override {
    if (started && !lost && !won) {
      uint32_t s = (now - t0) / 1000;
      if (s != secs) {
        secs = s;
        invalidate(Rect(0, 0, clientW(), 50));
      }
    }
  }
  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.flat ? cur.face : hex565(0xC0C0C0));
    int flags = 0;
    for (int r = 0; r < N; r++)
      for (int cc = 0; cc < N; cc++) flags += flag[r][cc];
    digits(c, 8, 9, MINES - flags);
    digits(c, flagBtn().x - 66, 9, secs);
    // Smiley button
    Rect f = face();
    ui::button(c, f, "", faceDown);
    int cx = f.x + 20 + faceDown, cy = f.y + 20 + faceDown;
    c.fillCircle(cx, cy, 13, hex565(0xF5D33B));
    c.circle(cx, cy, 13, 0);
    if (lost) {
      ui::glyphClose(c, cx - 5, cy - 4, 2, 0);
      ui::glyphClose(c, cx + 5, cy - 4, 2, 0);
      c.hline(cx - 5, cy + 6, 10, 0);
    } else {
      c.fillRect(cx - 6, cy - 5, 3, 3, 0);
      c.fillRect(cx + 4, cy - 5, 3, 3, 0);
      if (won) c.fillRect(cx - 9, cy - 6, 18, 3, 0);   // sunglasses
      for (int i = -6; i <= 6; i++) c.pixel(cx + i, cy + 5 + (i * i) / 12, 0);
    }
    ui::button(c, flagBtn(), "", flagMode);
    c.vline(flagBtn().x + 20, flagBtn().y + 8, 20, 0);
    c.fillRect(flagBtn().x + 21, flagBtn().y + 8, 12, 8, hex565(0xE02020));
    // Board
    static const uint32_t NUMC[9] = {0, 0x0000FF, 0x008000, 0xFF0000, 0x000080, 0x800000, 0x008080, 0x000000, 0x808080};
    for (int r = 0; r < N; r++)
      for (int cc = 0; cc < N; cc++) {
        Rect cr = cellR(r, cc);
        bool showMine = (lost && mine[r][cc]);
        if (open_[r][cc] || showMine) {
          c.fillRect(cr, (r == boomR && cc == boomC) ? hex565(0xFF0000) : hex565(0xC0C0C0));
          c.rect(cr.x, cr.y, cr.w, cr.h, hex565(0x808080));
          if (mine[r][cc]) {
            c.fillCircle(cr.x + 16, cr.y + 16, 7, 0);
            c.line(cr.x + 6, cr.y + 16, cr.x + 26, cr.y + 16, 0);
            c.line(cr.x + 16, cr.y + 6, cr.x + 16, cr.y + 26, 0);
            c.fillRect(cr.x + 13, cr.y + 12, 3, 3, 0xFFFF);
          } else if (cnt[r][cc]) {
            char t[2] = {(char)('0' + cnt[r][cc]), 0};
            c.textAligned(cr, t, font_ui_b, hex565(NUMC[cnt[r][cc]]));
          }
        } else {
          bool pressed = r == pressR && cc == pressC && !flag[r][cc];
          c.fillRect(cr, hex565(0xC0C0C0));
          if (pressed) c.rect(cr.x, cr.y, cr.w, cr.h, hex565(0x808080));
          else {
            c.hline(cr.x, cr.y, cr.w - 1, 0xFFFF);
            c.vline(cr.x, cr.y, cr.h - 1, 0xFFFF);
            c.hline(cr.x + 1, cr.y + 1, cr.w - 3, 0xFFFF);
            c.vline(cr.x + 1, cr.y + 1, cr.h - 3, 0xFFFF);
            c.hline(cr.x, cr.bottom() - 1, cr.w, hex565(0x808080));
            c.vline(cr.right() - 1, cr.y, cr.h, hex565(0x808080));
            c.hline(cr.x + 1, cr.bottom() - 2, cr.w - 2, hex565(0x808080));
            c.vline(cr.right() - 2, cr.y + 1, cr.h - 2, hex565(0x808080));
          }
          if (flag[r][cc]) {
            c.vline(cr.x + 14, cr.y + 7, 18, 0);
            c.fillRect(cr.x + 15, cr.y + 7, 9, 7, hex565(0xE02020));
            c.fillRect(cr.x + 9, cr.y + 24, 12, 2, 0);
          }
        }
      }
    if (won) c.textAligned(Rect(0, board().bottom() + 4, s.w, 26), "You won!", font_ui_b, cur.text);
    else if (lost) c.textAligned(Rect(0, board().bottom() + 4, s.w, 26), "Boom! Click the face to play again.", font_ui, cur.text);
  }
  void onMouse(const InputEvent &e, int x, int y) override {
    if (face().contains(x, y) || faceDown) {
      if (e.type == EV_DOWN) faceDown = 1;
      if (e.type == EV_UP) {
        faceDown = 0;
        if (face().contains(x, y)) reset();
      }
      invalidate(face());
      return;
    }
    if (e.type == EV_DOWN && flagBtn().contains(x, y)) {
      flagMode = !flagMode;
      invalidate(flagBtn());
      return;
    }
    if (lost || won || !board().contains(x, y)) {
      if (e.type == EV_UP && pressR >= 0) {
        invalidate(cellR(pressR, pressC));
        pressR = -1;
      }
      return;
    }
    int r = (y - board().y) / CELL, c = (x - board().x) / CELL;
    bool flagging = e.button == BTN_RIGHT || flagMode;
    if (e.type == EV_DOWN && flagging) {
      if (!open_[r][c]) {
        flag[r][c] ^= 1;
        snd::play(snd::S_FLAG);
      }
      invalidate();
      return;
    }
    if (e.type == EV_DOWN) {
      pressR = r;
      pressC = c;
      invalidate(cellR(r, c));
    } else if (e.type == EV_UP && pressR >= 0) {
      int pr = pressR, pc = pressC;
      pressR = -1;
      if (pr != r || pc != c || flag[r][c]) {
        invalidate(cellR(pr, pc));
        return;
      }
      if (!started) place(r, c);
      if (mine[r][c]) {
        lost = true;
        boomR = r;
        boomC = c;
        snd::play(snd::S_BOOM);
      } else {
        reveal(r, c);
        checkWin();
        snd::play(won ? snd::S_WIN : snd::S_REVEAL);
      }
      invalidate();
    }
  }
};

App *create_mines() { return new MinesApp(); }
