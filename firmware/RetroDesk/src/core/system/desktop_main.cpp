// RetroDesk – shared main loop
#include "desktop_main.h"
#include "platform.h"
#include "../window/wm.h"
#include "../gfx/screen.h"
#include "../input/input.h"
#include "../ui/theme.h"
#include "net.h"

void alarm_poll();   // apps/alarm
void music_poll();   // apps/music

namespace desktop {

static const uint32_t SWATCH[8] = {0x008080, 0x2F4F7F, 0x3A6B35, 0x6B2D5C, 0x8A4B20, 0x202020, 0x5A5A8A, 0xB08D57};

void applySavedSettings() {
  int d = plat::getInt("cDesk", 0), t = plat::getInt("cTitle", 1);
  theme::setCustom(hex565(SWATCH[d & 7]), hex565(0xC0C0C0), hex565(SWATCH[t & 7]), hex565(SWATCH[t & 7]));
  theme::apply((ThemeId)(plat::getInt("theme", THEME_RETRO) % THEME_COUNT));
  input::setSpeed(plat::getInt("speed", 5));
  plat::setBrightness(plat::getInt("bright", 80));
  wm::setScreenSaver(plat::getInt("saverMin", 5), plat::getInt("saverKind", 0));
}

void loopOnce() {
  InputEvent e;
  int n = 0;
  while (n < 32 && input::poll(e)) {
    wm::handle(e);
    n++;
  }
  net::poll();
  alarm_poll();   // the alarm clock rings even when its window is closed
  music_poll();   // next song while the Music window is minimized
  wm::tick(plat::millis());
  wm::render();
}

}  // namespace desktop
