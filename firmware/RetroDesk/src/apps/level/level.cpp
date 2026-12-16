// RetroDesk – Level: a bubble level, and the place where the motion sensor is calibrated.
// Calibration has two steps: lay the board flat (screen up), then stand it on its bottom edge.
// After that every app knows which way is down (FlipTimer, Marble, the pet).
#include "../../core/window/app.h"
#include "../../core/system/motion.h"
#include "../../core/audio/sound.h"
#include <math.h>
#include <stdio.h>

using theme::cur;

class LevelApp : public App {
  float ax = 0, ay = 0, az = 1, sx = 0, sy = 0;   // raw and smoothed tilt
  int step = 0;                                   // 0 = level, 1 = calibrating (flat), 2 = calibrating (upright)
  const char *msg = nullptr;
  int down = -1;
  enum { B_CAL, B_RESET, B_COUNT };

  Rect btn(int i) const { return Rect(clientW() - 8 - (B_COUNT - i) * 132 + 6, clientH() - 42, 126, 36); }

 public:
  void onOpen() override {
    if (!motion::available()) msg = "No motion sensor on this board.";
    else if (!motion::calibrated()) msg = "Not calibrated yet: click Calibrate.";
  }
  uint16_t tickInterval() override { return 50; }
  void onTick(uint32_t) override {
    if (!motion::read(ax, ay, az)) return;
    sx += (ax - sx) * 0.25f;
    sy += (ay - sy) * 0.25f;
    invalidate(Rect(0, 0, clientW(), clientH() - 78));
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    int W = clientW(), H = clientH() - 78;
    if (step) {
      c.textAligned(Rect(10, 10, W - 20, 30), step == 1 ? "Step 1 of 2" : "Step 2 of 2", font_ui_b, cur.text);
      c.textWrap(Rect(20, 50, W - 40, H - 60),
                 step == 1 ? "Lay the board flat on the table with the screen facing up, keep it still, then click Next."
                           : "Now stand the board on its bottom edge (the taskbar side) with the screen facing you, then click Next.",
                 font_ui, cur.text);
    } else {
      // circular bubble vial
      int cx = W / 2, cy = 16 + (H - 40) / 2, R = (H - 40) / 2 - 8;
      c.fillCircle(cx, cy, R + 4, hex565(0x404040));
      c.fillCircle(cx, cy, R, hex565(0xC8E070));
      c.circle(cx, cy, R / 4, hex565(0x506020));
      c.hline(cx - R, cy, 2 * R, hex565(0x8AA040));
      c.vline(cx, cy - R, 2 * R, hex565(0x8AA040));
      // the bubble floats to the high side
      float bx = sx, by = sy, m = sqrtf(bx * bx + by * by);
      if (m > 1) bx /= m, by /= m;
      int px = cx + (int)(bx * (R - 18) * 2.5f), py = cy + (int)(by * (R - 18) * 2.5f);
      float dx = px - cx, dy = py - cy, d = sqrtf(dx * dx + dy * dy);
      if (d > R - 18) px = cx + (int)(dx / d * (R - 18)), py = cy + (int)(dy / d * (R - 18));
      bool flat = fabsf(sx) < 0.02f && fabsf(sy) < 0.02f;
      c.fillCircle(px, py, 16, flat ? hex565(0xF8FFF0) : hex565(0xEEF6D8));
      c.circle(px, py, 16, hex565(0x506020));
      char t[48];
      float angX = atan2f(sx, az) * 57.2958f, angY = atan2f(sy, az) * 57.2958f;
      snprintf(t, sizeof(t), "%+.1f°  %+.1f°%s", angX, angY, flat ? "  level" : "");
      c.textAligned(Rect(0, H - 26, W, 24), t, font_ui_b, cur.text);
    }
    if (msg) c.textAligned(Rect(10, clientH() - 72, W - 20, 26), msg, font_ui, cur.text);
    static const char *L[B_COUNT] = {"Calibrate", "Reset"};
    for (int i = 0; i < B_COUNT; i++) {
      const char *l = i == B_CAL && step ? "Next" : i == B_RESET && step ? "Cancel" : L[i];
      ui::button(c, btn(i), l, down == i, motion::available());
    }
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    int hit = -1;
    for (int i = 0; i < B_COUNT; i++)
      if (btn(i).contains(x, y)) hit = i;
    if (e.type == EV_DOWN && e.button == BTN_LEFT && hit >= 0 && motion::available()) {
      down = hit;
      invalidate();
      return;
    }
    if (e.type != EV_UP || down < 0) return;
    int d = down;
    down = -1;
    if (d == hit) {
      if (d == B_RESET) {
        if (step) step = 0, msg = "Calibration cancelled.";
        else motion::resetCalibration(), msg = "Calibration cleared.";
      } else if (step == 0) step = 1, msg = nullptr;
      else if (step == 1) {
        if (motion::calibrateFlat()) step = 2, msg = nullptr;
        else msg = "Hold it flat and still, then try again.";
      } else {
        if (motion::calibrateUpright()) {
          step = 0;
          msg = "Calibrated.";
          snd::play(snd::S_NOTIFY);
        } else
          msg = "Stand it upright on its bottom edge and try again.";
      }
    }
    invalidate();
  }
};

App *create_level() { return new LevelApp(); }
