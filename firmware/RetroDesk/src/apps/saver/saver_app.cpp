// RetroDesk – Screen saver settings: which saver, after how many idle minutes, preview
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/window/saver.h"
#include "../../core/system/platform.h"
#include <stdio.h>

using theme::cur;

static const int TIMES[] = {0, 1, 2, 5, 10, 30};

class SaverApp : public App {
  int kind = 0, minutes = 5, down = -1;
  Rect kindR(int i) const { return Rect(20, 34 + i * 30, 200, 26); }
  Rect timeR(int i) const { return Rect(20 + (i % 3) * 110, 160 + (i / 3) * 30, 104, 26); }
  Rect preview() const { return Rect(clientW() - 130, clientH() - 44, 120, 34); }
  void apply() {
    plat::setInt("saverKind", kind);
    plat::setInt("saverMin", minutes);
    wm::setScreenSaver(minutes, kind);
    invalidate();
  }

 public:
  void onOpen() override {
    kind = plat::getInt("saverKind", 0);
    minutes = plat::getInt("saverMin", 5);
  }
  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    c.text(12, 6, "Screen saver:", font_ui_b, cur.text);
    for (int i = 0; i < saver::COUNT; i++) ui::radio(c, kindR(i).x, kindR(i).y, saver::name(i), kind == i);
    c.text(12, 132, "Start after:", font_ui_b, cur.text);
    for (int i = 0; i < 6; i++) {
      char b[16];
      if (TIMES[i]) snprintf(b, sizeof(b), "%d min", TIMES[i]);
      else snprintf(b, sizeof(b), "Never");
      ui::radio(c, timeR(i).x, timeR(i).y, b, minutes == TIMES[i]);
    }
    ui::button(c, preview(), "Preview", down == 0);
  }
  void onMouse(const InputEvent &e, int x, int y) override {
    if (e.type == EV_DOWN && e.button == BTN_LEFT) {
      for (int i = 0; i < saver::COUNT; i++)
        if (kindR(i).contains(x, y)) {
          kind = i;
          apply();
        }
      for (int i = 0; i < 6; i++)
        if (timeR(i).contains(x, y)) {
          minutes = TIMES[i];
          apply();
        }
      if (preview().contains(x, y)) {
        down = 0;
        invalidate(preview());
      }
    } else if (e.type == EV_UP && down == 0) {
      down = -1;
      invalidate(preview());
      if (preview().contains(x, y)) wm::startSaver(kind);
    }
  }
};

App *create_saver() { return new SaverApp(); }
