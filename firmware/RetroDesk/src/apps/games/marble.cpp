// RetroDesk – Marble: tilt the board to roll the ball through the maze into the hole.
// Without a motion sensor the ball follows the mouse pointer instead (hold the left button).
#include "../../core/window/app.h"
#include "../../core/system/motion.h"
#include "../../core/audio/sound.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

using theme::cur;

class MarbleApp : public App {
  static const int GW = 12, GH = 10;   // maze cells
  // '#' wall, '.' floor, 'S' start, 'O' hole, 'x' trap hole (back to start)
  static constexpr const char *LEVELS[3][GH] = {
      {"############", "#S...#.....#", "#.##.#.###.#", "#.#..#...#.#", "#.#.####.#.#", "#.#......#.#", "#.######.#.#",
       "#......#.#.#", "######...#O#", "############"},
      {"############", "#S.#.......#", "#..#.#####.#", "#.x#.#...#.#", "#.##.#.#.#.#", "#....#.#x#.#", "####.#.#.#.#",
       "#x...#.#...#", "#.#####.##O#", "############"},
      {"############", "#S#.....x..#", "#.#.###.##.#", "#...#x#....#", "###.#.####.#", "#x..#....#.#", "#.###.##x#.#",
       "#...#..#...#", "#.#...x#..O#", "############"},
  };
  int level = 0, falls = 0;
  float bx, by, vx = 0, vy = 0;   // ball position in pixels (client), velocity
  uint32_t last = 0, won = 0;
  bool mouseHeld = false;
  int mx = 0, my = 0;

  int cell() const {
    int a = (clientW() - 8) / GW, b = (clientH() - 34) / GH;
    return a < b ? a : b;
  }
  int ox() const { return (clientW() - cell() * GW) / 2; }
  int oy() const { return 30; }
  char at(int cx, int cy) const {
    if (cx < 0 || cy < 0 || cx >= GW || cy >= GH) return '#';
    return LEVELS[level][cy][cx];
  }
  void reset() {
    for (int y = 0; y < GH; y++)
      for (int x = 0; x < GW; x++)
        if (LEVELS[level][y][x] == 'S') bx = ox() + x * cell() + cell() / 2.0f, by = oy() + y * cell() + cell() / 2.0f;
    vx = vy = 0;
  }
  bool solid(float px, float py) const {
    int cx = (int)floorf((px - ox()) / cell()), cy = (int)floorf((py - oy()) / cell());
    return at(cx, cy) == '#';
  }

 public:
  void onOpen() override {
    reset();
    last = 0;
  }
  uint16_t tickInterval() override { return 20; }
  void onTick(uint32_t now) override {
    float dt = last ? (now - last) / 1000.0f : 0.02f;
    if (dt > 0.05f) dt = 0.05f;
    last = now;
    if (won) {
      if (now - won > 1500) {
        won = 0;
        level = (level + 1) % 3;
        reset();
        invalidate();
      }
      return;
    }
    float gx = 0, gy = 0, gz;
    if (motion::available() && motion::read(gx, gy, gz)) {
      gx = -gx, gy = -gy;   // the ball rolls toward the low side
    } else if (mouseHeld) {
      gx = (mx - bx) / 80.0f, gy = (my - by) / 80.0f;
    }
    float r = cell() * 0.32f, acc = 900.0f;
    vx = (vx + gx * acc * dt) * 0.985f;
    vy = (vy + gy * acc * dt) * 0.985f;
    // move axis by axis and bounce off walls
    float nx = bx + vx * dt;
    if (solid(nx + (vx > 0 ? r : -r), by - r * 0.7f) || solid(nx + (vx > 0 ? r : -r), by + r * 0.7f)) {
      if (fabsf(vx) > 80) snd::play(snd::S_BOUNCE);
      vx = -vx * 0.35f;
    } else bx = nx;
    float ny = by + vy * dt;
    if (solid(bx - r * 0.7f, ny + (vy > 0 ? r : -r)) || solid(bx + r * 0.7f, ny + (vy > 0 ? r : -r))) {
      if (fabsf(vy) > 80) snd::play(snd::S_BOUNCE);
      vy = -vy * 0.35f;
    } else by = ny;
    // holes
    int cx = (int)((bx - ox()) / cell()), cy = (int)((by - oy()) / cell());
    float ccx = ox() + cx * cell() + cell() / 2.0f, ccy = oy() + cy * cell() + cell() / 2.0f;
    bool overHole = fabsf(bx - ccx) < cell() * 0.25f && fabsf(by - ccy) < cell() * 0.25f;
    if (overHole && at(cx, cy) == 'O') {
      won = now;
      snd::play(snd::S_GOAL);
    } else if (overHole && at(cx, cy) == 'x') {
      falls++;
      snd::play(snd::S_LOSE);
      reset();
    }
    invalidate();
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, hex565(0x6B4A2B));
    char t[48];
    snprintf(t, sizeof(t), "Level %d / 3     falls: %d", level + 1, falls);
    c.textAligned(Rect(0, 2, clientW(), 26), won ? "Well done!" : t, font_ui_b, 0xFFFF);
    int cs = cell();
    for (int y = 0; y < GH; y++)
      for (int x = 0; x < GW; x++) {
        int px = ox() + x * cs, py = oy() + y * cs;
        char ch = at(x, y);
        if (ch == '#') {
          c.fillRect(px, py, cs, cs, hex565(0x8A5A2B));
          c.hline(px, py, cs, hex565(0xB07A45));
          c.vline(px, py, cs, hex565(0xB07A45));
        } else {
          c.fillRect(px, py, cs, cs, hex565(0xD9B98C));
          if (ch == 'O') c.fillCircle(px + cs / 2, py + cs / 2, cs * 3 / 8, hex565(0x1E6B2A));
          if (ch == 'x') c.fillCircle(px + cs / 2, py + cs / 2, cs * 3 / 8, hex565(0x202020));
        }
      }
    int r = (int)(cs * 0.32f);
    c.fillCircle((int)bx + 2, (int)by + 3, r, hex565(0x5A4026));
    c.fillCircle((int)bx, (int)by, r, hex565(0x9AA4B0));
    c.fillCircle((int)bx - r / 3, (int)by - r / 3, r / 3, 0xFFFF);
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    mx = x, my = y;
    if (e.type == EV_DOWN && e.button == BTN_LEFT) mouseHeld = true;
    if (e.type == EV_UP) mouseHeld = false;
  }
};

App *create_marble() { return new MarbleApp(); }
