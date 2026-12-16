// RetroDesk – Star Shooter. The ship follows the mouse / finger, hold the button to fire.
// Shoot the invaders before they reach the bottom.
#include "../../core/window/app.h"
#include "../../core/audio/sound.h"
#include "../../core/system/platform.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

using theme::cur;

class ShooterApp : public App {
  struct Obj {
    float x, y, vx, vy;
    bool on;
  };
  static const int NB = 12, NE = 10, NSTAR = 40;
  Obj bullets[NB], enemies[NE];
  struct Star {
    float x, y, v;
  } stars[NSTAR];
  float sx = 0;
  bool firing = false, over = false;
  int score = 0, lives = 3, wave = 1;
  uint32_t last = 0, lastShot = 0, lastSpawn = 0;

  int W() const { return clientW(); }
  int H() const { return clientH(); }

  void reset() {
    memset(bullets, 0, sizeof(bullets));
    memset(enemies, 0, sizeof(enemies));
    score = 0;
    lives = 3;
    wave = 1;
    over = false;
    sx = W() / 2;
  }

  // 11x8 invader and 11x9 ship, drawn with 2x pixels
  static void sprite(Canvas &c, const char *rows[], int n, int x, int y, uint16_t col) {
    for (int j = 0; j < n; j++)
      for (int i = 0; rows[j][i]; i++)
        if (rows[j][i] == '#') c.fillRect(x + i * 2, y + j * 2, 2, 2, col);
  }

 public:
  void onOpen() override {
    for (Star &s : stars) {
      s.x = rand() % 400;
      s.y = rand() % 400;
      s.v = 20 + rand() % 60;
    }
    reset();
  }
  uint16_t tickInterval() override { return 33; }
  void onTick(uint32_t now) override {
    float dt = last ? (now - last) / 1000.0f : 0.033f;
    last = now;
    if (dt > 0.06f) dt = 0.06f;
    for (Star &s : stars) {
      s.y += s.v * dt;
      if (s.y > H()) {
        s.y = 32;
        s.x = rand() % W();
      }
    }
    if (!over) {
      if (firing && now - lastShot > 220)
        for (Obj &b : bullets)
          if (!b.on) {
            b = {sx, (float)H() - 40, 0, -420, true};
            lastShot = now;
            snd::play(snd::S_SHOOT);
            break;
          }
      uint32_t spawnEvery = 1400 > (uint32_t)wave * 100 ? 1400 - wave * 100 : 300;
      if (now - lastSpawn > spawnEvery)
        for (Obj &e : enemies)
          if (!e.on) {
            e = {(float)(20 + rand() % (W() - 40)), 30, (float)(rand() % 60 - 30), 30.0f + wave * 6, true};
            lastSpawn = now;
            break;
          }
      for (Obj &b : bullets)
        if (b.on) {
          b.y += b.vy * dt;
          if (b.y < 30) b.on = false;
        }
      for (Obj &e : enemies)
        if (e.on) {
          e.x += e.vx * dt;
          e.y += e.vy * dt;
          if (e.x < 12 || e.x > W() - 12) e.vx = -e.vx;
          for (Obj &b : bullets)
            if (b.on && fabsf(b.x - e.x) < 13 && fabsf(b.y - e.y) < 10) {
              b.on = e.on = false;
              score += 10;
              snd::play(snd::S_EXPLODE);
              if (score % 200 == 0) {
                wave++;
                snd::play(snd::S_WIN);
              }
            }
          if (e.on && e.y > H() - 50) {
            e.on = false;
            if (--lives <= 0) over = true;
            snd::play(over ? snd::S_BOOM : snd::S_HIT);
          }
        }
    }
    invalidate();
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, 0x0000);
    for (const Star &st : stars) {
      uint8_t b = (uint8_t)(st.v * 3);
      c.pixel((int)st.x, (int)st.y, rgb(b, b, b));
    }
    static const char *INV[] = {"..#.....#..", "...#...#...", "..#######..", ".##.###.##.", "###########", "#.#######.#", "#.#.....#.#", "...##.##..."};
    static const char *SHIP[] = {".....#.....", "....###....", "....###....", ".#..###..#.", ".#.#####.#.", "###########", "###########", "##.#...#.##", "#.........#"};
    for (const Obj &e : enemies)
      if (e.on) sprite(c, INV, 8, (int)e.x - 11, (int)e.y - 8, hex565(0x5CE65C));
    for (const Obj &b : bullets)
      if (b.on) c.fillRect((int)b.x - 1, (int)b.y - 6, 3, 10, hex565(0xF5D33B));
    if (!over) sprite(c, SHIP, 9, (int)sx - 11, H() - 30, hex565(0x5ED0F0));
    char t[40];
    snprintf(t, sizeof(t), "Score %d", score);
    c.text(10, 4, t, font_ui_b, 0xFFFF);
    snprintf(t, sizeof(t), "Wave %d   Lives %d", wave, lives);
    c.text(W() - 10 - Canvas::textWidth(t, font_ui), 4, t, font_ui, hex565(0xA0B0D0));
    if (over) {
      c.textAligned(Rect(0, H() / 2 - 30, W(), 34), "GAME OVER", font_big, hex565(0xFF5050));
      c.textAligned(Rect(0, H() / 2 + 10, W(), 30), "Click to play again", font_ui, 0xFFFF);
    }
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    if (e.type == EV_MOVE || e.type == EV_DOWN) sx = x < 12 ? 12 : x > W() - 12 ? W() - 12 : x;
    if (e.type == EV_DOWN && e.button == BTN_LEFT) {
      if (over) reset();
      else firing = true;
    }
    if (e.type == EV_UP) firing = false;
  }
};

App *create_shooter() { return new ShooterApp(); }
