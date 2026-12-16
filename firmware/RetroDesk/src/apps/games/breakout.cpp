// RetroDesk – Breakout. Move the mouse (or finger) to steer the paddle, click to launch the
// ball. Only the moving parts are redrawn, so it runs smoothly without a frame buffer too.
#include "../../core/window/app.h"
#include "../../core/audio/sound.h"
#include "../../core/system/platform.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

using theme::cur;

class BreakoutApp : public App {
  static const int BC = 8, BR = 6, BW = 40, BH = 16, TOP = 40, PW = 64, PH = 10, BALL = 8;
  uint8_t bricks[BR][BC];
  float bx, by, vx, vy;
  int px = 0, lives = 3, score = 0, level = 1, left = 0;
  bool stuck = true, over = false;
  uint32_t last = 0;

  int W() const { return clientW(); }
  int H() const { return clientH(); }
  int offX() const { return (W() - BC * (BW + 2)) / 2; }
  Rect brickR(int r, int c) const { return Rect(offX() + c * (BW + 2), TOP + r * (BH + 2), BW, BH); }
  Rect paddleR() const { return Rect(px - PW / 2, H() - 28, PW, PH); }
  Rect ballR() const { return Rect((int)bx - BALL / 2, (int)by - BALL / 2, BALL, BALL); }
  Rect hud() const { return Rect(0, 0, W(), 30); }

  void newLevel() {
    memset(bricks, 1, sizeof(bricks));
    left = BR * BC;
    stuck = true;
    invalidate();
  }
  void resetGame() {
    lives = 3;
    score = 0;
    level = 1;
    over = false;
    px = W() / 2;
    newLevel();
  }

 public:
  void onOpen() override { resetGame(); }
  uint16_t tickInterval() override { return 20; }
  void onTick(uint32_t now) override {
    float dt = last ? (now - last) / 1000.0f : 0.02f;
    last = now;
    if (dt > 0.05f) dt = 0.05f;
    Rect oldBall = ballR();
    if (stuck || over) {
      bx = px;
      by = H() - 28 - BALL;
    } else {
      bx += vx * dt;
      by += vy * dt;
      if (bx < BALL / 2) { bx = BALL / 2; vx = fabsf(vx); snd::play(snd::S_BOUNCE); }
      if (bx > W() - BALL / 2) { bx = W() - BALL / 2; vx = -fabsf(vx); snd::play(snd::S_BOUNCE); }
      if (by < 32 + BALL / 2) { by = 32 + BALL / 2; vy = fabsf(vy); snd::play(snd::S_BOUNCE); }
      Rect p = paddleR();
      if (vy > 0 && ballR().overlaps(p)) {   // the hit position decides the angle
        float k = (bx - px) / (PW / 2.0f);
        float sp = sqrtf(vx * vx + vy * vy);
        vx = sp * k * 0.8f;
        vy = -sqrtf(sp * sp - vx * vx);
        snd::play(snd::S_BOUNCE);
      }
      for (int r = 0; r < BR; r++)
        for (int c = 0; c < BC; c++)
          if (bricks[r][c] && ballR().overlaps(brickR(r, c))) {
            bricks[r][c] = 0;
            left--;
            snd::play(snd::S_BRICK);
            score += (BR - r) * 10;
            Rect b = brickR(r, c);
            if (bx < b.x || bx > b.right()) vx = -vx;
            else vy = -vy;
            invalidate(b);
            invalidate(hud());
            r = BR;
            break;
          }
      if (left == 0) {
        level++;
        snd::play(snd::S_WIN);
        newLevel();
      }
      if (by > H()) {
        lives--;
        stuck = true;
        if (lives <= 0) over = true;
        snd::play(over ? snd::S_BOOM : snd::S_LOSE);
        invalidate();
      }
    }
    Rect nb = ballR();
    invalidate(oldBall.unite(nb));
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, hex565(0x0A0E1A));
    char t[48];
    snprintf(t, sizeof(t), "Score %d", score);
    c.text(10, 4, t, font_ui_b, 0xFFFF);
    snprintf(t, sizeof(t), "Level %d   Lives %d", level, lives);
    c.text(W() - 10 - Canvas::textWidth(t, font_ui), 4, t, font_ui, hex565(0xA0B0D0));
    c.hline(0, 30, W(), hex565(0x2B3250));
    static const uint32_t COL[BR] = {0xE0383C, 0xF08A24, 0xF5D33B, 0x3CB043, 0x2F6FDB, 0x8E5BD8};
    for (int r = 0; r < BR; r++)
      for (int cc = 0; cc < BC; cc++)
        if (bricks[r][cc]) {
          Rect b = brickR(r, cc);
          c.fillRect(b, hex565(COL[r]));
          c.hline(b.x, b.y, b.w, theme::lighten(hex565(COL[r]), 90));
          c.hline(b.x, b.bottom() - 1, b.w, theme::darken(hex565(COL[r]), 90));
        }
    Rect p = paddleR();
    c.fillRoundRect(p.x, p.y, p.w, p.h, 4, hex565(0xC6C6C6));
    c.fillCircle((int)bx, (int)by, BALL / 2, 0xFFFF);
    if (over) c.textAligned(Rect(0, H() / 2, W(), 30), "Game over – click to play again", font_ui_b, 0xFFFF);
    else if (stuck) c.textAligned(Rect(0, H() / 2 + 20, W(), 30), "Click to launch", font_ui, hex565(0xA0B0D0));
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    if (e.type == EV_MOVE || e.type == EV_DOWN) {
      int np = x < PW / 2 ? PW / 2 : x > W() - PW / 2 ? W() - PW / 2 : x;
      if (np != px) {
        Rect old = paddleR();
        px = np;
        invalidate(old.unite(paddleR()));
      }
    }
    if (e.type == EV_DOWN && e.button == BTN_LEFT) {
      if (over) {
        resetGame();
        return;
      }
      if (stuck) {
        stuck = false;
        float sp = 240 + level * 30;
        vx = sp * 0.5f;
        vy = -sp * 0.866f;
        invalidate(Rect(0, H() / 2, W(), 60));
      }
    }
  }
};

App *create_breakout() { return new BreakoutApp(); }
