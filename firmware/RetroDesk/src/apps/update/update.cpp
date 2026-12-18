// RetroDesk – System Update: checks the project's website for a newer version and installs it
// over Wi-Fi. Settings, the Wi-Fi password and the SD card stay as they are.
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/window/dialogs.h"
#include "../../core/system/net.h"
#include "../../core/system/platform.h"
#include "../../core/system/updater.h"
#include "../../config/version.h"
#include "../music/deck.h"
#include <stdio.h>
#include <string.h>

using theme::cur;

class UpdateApp : public App {
  int down = -1;
  updater::State last = updater::IDLE;
  int lastPct = -1;

  Rect checkRect() const { return Rect(14, 86, 170, 34); }
  Rect installRect() const { return Rect(clientW() - 184, 86, 170, 34); }

 public:
  uint16_t tickInterval() override { return 200; }
  void onTick(uint32_t) override {
    updater::State s = updater::state();
    int p = updater::progress();
    if (s != last || p != lastPct) {
      last = s;
      lastPct = p;
      invalidate();
    }
  }

  void onDraw(Canvas &c, const Rect &r) override {
    c.fillRect(r, cur.face);
    int W = clientW();
    c.icon(14, 12, ICON_UPDATE, 4);
    char t[96];
    snprintf(t, sizeof(t), "RetroDesk " RD_VERSION);
    c.textAligned(Rect(76, 10, W - 90, 26), t, font_ui_b, cur.text, ALIGN_LEFT);
    snprintf(t, sizeof(t), "%s  ·  program slot %s", plat::boardName(), updater::partitionNote());
    c.textAligned(Rect(76, 36, W - 90, 22), t, font_ui, cur.textDim, ALIGN_LEFT);
    bool can = updater::canUpdate();
    updater::State s = updater::state();
    bool busy = s == updater::CHECKING || s == updater::INSTALLING || s == updater::DONE;
    ui::button(c, checkRect(), "Check for updates", down == 0, can && !busy && net::state() == net::CONNECTED, true);
    if (s == updater::AVAILABLE || s == updater::INSTALLING || s == updater::DONE) {
      snprintf(t, sizeof(t), "Install %s", updater::latest());
      ui::button(c, installRect(), t, down == 1, s == updater::AVAILABLE);
    }
    Rect info(14, 130, W - 28, clientH() - 140);
    ui::field(c, info);
    Rect tx(info.x + 10, info.y + 8, info.w - 20, info.h - 16);
    const char *msg = nullptr;
    char m[200];
    if (!can)
      msg = "This board was installed without room for updates. Install this version once with the USB cable (the web installer on the project page). "
            "After that, updates work here over Wi-Fi.";
    else if (net::state() != net::CONNECTED)
      msg = "Connect to Wi-Fi to look for updates.";
    else
      switch (s) {
        case updater::IDLE: msg = "Updates come from maciej-ro.github.io/RetroDesk. Your settings, Wi-Fi and files stay."; break;
        case updater::CHECKING: msg = "Looking for a new version…"; break;
        case updater::LATEST:
          snprintf(m, sizeof(m), "You have the newest version (%s).", RD_VERSION);
          msg = m;
          break;
        case updater::AVAILABLE:
          snprintf(m, sizeof(m), "Version %s is available. %s", updater::latest(), updater::notes());
          msg = m;
          break;
        case updater::INSTALLING:
          snprintf(m, sizeof(m), "Downloading and installing… %d%%  Do not switch the board off.", updater::progress());
          msg = m;
          deck::bar(c, Rect(tx.x, tx.y + 48, tx.w, 20), updater::progress() * 10, false);
          break;
        case updater::DONE: msg = "Installed. Restarting…"; break;
        case updater::FAILED:
          snprintf(m, sizeof(m), "Did not work: %s", updater::error());
          msg = m;
          break;
      }
    if (msg) c.textWrap(Rect(tx.x, tx.y, tx.w, 46), msg, font_ui, cur.text);
    if (s != updater::INSTALLING)
      c.textWrap(Rect(tx.x, tx.bottom() - 44, tx.w, 44), "Or install a .bin file from the computer: Wi-Fi Transfer, tab Firmware update.", font_ui,
                 cur.textDim);
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    int hit = checkRect().contains(x, y) ? 0 : installRect().contains(x, y) ? 1 : -1;
    if (e.type == EV_DOWN && e.button == BTN_LEFT && hit >= 0) {
      down = hit;
      invalidate();
    } else if (e.type == EV_UP && down >= 0) {
      int d = down;
      down = -1;
      if (d == hit) {
        updater::State s = updater::state();
        if (d == 0 && updater::canUpdate() && s != updater::CHECKING && s != updater::INSTALLING) updater::check();
        if (d == 1 && s == updater::AVAILABLE) {
          char q[120];
          snprintf(q, sizeof(q), "Install RetroDesk %s now? The board restarts afterwards.", updater::latest());
          dialogs::confirm("System Update", q, [](bool yes) {
            if (yes) updater::install();
          }, "Install", "Cancel");
        }
      }
      invalidate();
    }
  }
};

App *create_update() { return new UpdateApp(); }
