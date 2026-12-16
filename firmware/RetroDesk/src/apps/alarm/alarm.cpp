// RetroDesk – Alarm Clock with a sunrise. Before the alarm the whole screen slowly turns from a
// dark night sky into a warm sunrise while the brightness rises; at the alarm time a chime plays.
// Tap / click = stop, wheel or right button = snooze. After stopping: a "good morning" screen.
// The alarm runs in the background (alarm_poll() is called by the desktop loop), so the app does
// not have to stay open – but RetroDesk has to be running.
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/ui/bigtext.h"
#include "../../core/gfx/screen.h"
#include "../../core/audio/sound.h"
#include "../../core/system/platform.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

using theme::cur;

namespace {
struct AlarmCfg {
  bool on = false;
  int h = 7, m = 0;
  int days = 0x1F;   // bit 0 = Monday … bit 6 = Sunday
  int sunrise = 15;  // minutes, 0 = off
  int snooze = 9;
};
AlarmCfg cfg;
bool cfgLoaded = false;

void loadCfg() {
  cfg.on = plat::getInt("alOn", 0);
  cfg.h = plat::getInt("alH", 7);
  cfg.m = plat::getInt("alM", 0);
  cfg.days = plat::getInt("alDays", 0x1F);
  cfg.sunrise = plat::getInt("alSun", 15);
  cfg.snooze = plat::getInt("alSnz", 9);
  cfgLoaded = true;
}
void saveCfg() {
  plat::setInt("alOn", cfg.on), plat::setInt("alH", cfg.h), plat::setInt("alM", cfg.m);
  plat::setInt("alDays", cfg.days), plat::setInt("alSun", cfg.sunrise), plat::setInt("alSnz", cfg.snooze);
}


// Seconds until the next alarm (-1 if none in the coming week)
long secondsToNext(const struct tm &now) {
  if (!cfg.on || !cfg.days) return -1;
  long nowS = now.tm_hour * 3600L + now.tm_min * 60 + now.tm_sec, alS = cfg.h * 3600L + cfg.m * 60;
  for (int d = 0; d < 8; d++) {
    int wd = (now.tm_wday + d) % 7;
    if (!(cfg.days & (1 << ((wd + 6) % 7)))) continue;
    long s = d * 86400L + alS - nowS;
    if (s > 0) return s;
  }
  return -1;
}

// ---- the full screen sunrise / ringing / good morning view ----
enum Phase { IDLE, SUNRISE, RINGING, MORNING };
Phase phase = IDLE;
uint32_t phaseStart = 0, sunriseMs = 0, lastChime = 0, lastFrame = 0, snoozeUntil = 0;
bool testMode = false;

uint16_t mix(uint32_t a, uint32_t b, float t) {
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  int r = ((a >> 16) & 255) + (int)((((b >> 16) & 255) - (int)((a >> 16) & 255)) * t);
  int g = ((a >> 8) & 255) + (int)((((b >> 8) & 255) - (int)((a >> 8) & 255)) * t);
  int bl = (a & 255) + (int)(((b & 255) - (int)(a & 255)) * t);
  return hex565((r << 16) | (g << 8) | bl);
}
// sky colours at the top / bottom for progress p (0 night .. 1 full morning)
void skyAt(float p, uint16_t &top, uint16_t &bottom) {
  static const uint32_t T[4] = {0x05070F, 0x1A1440, 0x6A3A7A, 0x7EC8F0};
  static const uint32_t B[4] = {0x0A0A18, 0x6A1A20, 0xF08A24, 0xFFE2A0};
  float f = p * 3;
  int i = f >= 3 ? 2 : (int)f;
  top = mix(T[i], T[i + 1], f - i);
  bottom = mix(B[i], B[i + 1], f - i);
}

void drawView(Canvas &c) {
  int W = screen::width(), H = screen::height(), S = W < H ? W : H;
  struct tm t;
  bool haveTime = plat::localTime(&t);
  float p = phase == SUNRISE ? (float)(plat::millis() - phaseStart) / (sunriseMs ? sunriseMs : 1) : 1;
  if (p > 1) p = 1;
  uint16_t top, bottom;
  skyAt(phase == MORNING ? 1 : p, top, bottom);
  Rect cl = c.clip();
  for (int y = cl.y; y < cl.bottom(); y++) c.hline(cl.x, y, cl.w, blend565(top, bottom, y * 255 / H));
  // the sun rises from below the horizon
  int sunY = H + 60 - (int)(p * H * 0.55f);
  uint16_t sun = mix(0xC03010, 0xFFF0B0, p);
  c.fillCircle(W / 2, sunY, 90, blend565(sun, bottom, 140));
  c.fillCircle(W / 2, sunY, 70, sun);
  big::Rot r(c, S, 0);
  char tt[8] = "--:--";
  if (haveTime) snprintf(tt, sizeof(tt), "%02d:%02d", t.tm_hour, t.tm_min);
  int dh = S / 5, dw = big::digitsWidth(tt, dh);
  uint16_t ink = p < 0.6f ? hex565(0xE8C8A0) : hex565(0x302018);
  big::digits(r, (W - dw) / 2, H / 4, tt, dh, ink, 0xFFFF);
  const char *msg = phase == SUNRISE ? "GOOD MORNING SOON" : phase == RINGING ? "TAP TO STOP" : "GOOD MORNING!";
  big::text(r, (W - big::textWidth(msg, 4)) / 2, H / 4 + dh + 30, msg, 4, ink);
  if (phase == RINGING) {
    char sn[32];
    snprintf(sn, sizeof(sn), "WHEEL: SNOOZE %d MIN", cfg.snooze);
    big::text(r, (W - big::textWidth(sn, 2)) / 2, H / 4 + dh + 80, sn, 2, ink);
  }
  if (phase == MORNING && haveTime) {
    static const char *DAY[7] = {"SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"};
    static const char *MON[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    char d[40];
    snprintf(d, sizeof(d), "%s %d %s", DAY[t.tm_wday], t.tm_mday, MON[t.tm_mon]);
    big::text(r, (W - big::textWidth(d, 3)) / 2, H / 4 + dh + 80, d, 3, ink);
  }
}

void restoreBrightness() { plat::setBrightness(plat::getInt("bright", 80)); }

void finish() {
  phase = IDLE;
  testMode = false;
  restoreBrightness();
  wm::endExclusive();
}

void onInput(const InputEvent &e) {
  if (phase == RINGING) {
    if (e.type == EV_WHEEL || (e.type == EV_DOWN && (e.button == BTN_RIGHT || e.button == BTN_MIDDLE))) {
      snoozeUntil = plat::millis() + cfg.snooze * 60000u;   // snooze
      phase = IDLE;
      restoreBrightness();
      wm::endExclusive();
      wm::message("Alarm", "Snoozed. The alarm rings again in a few minutes.");
    } else if (e.type == EV_DOWN) {
      phase = MORNING;
      phaseStart = plat::millis();
      wm::invalidateAll();
    }
  } else if (e.type == EV_DOWN) {
    if (phase == MORNING || testMode) finish();
    else if (phase == SUNRISE) {   // touching during the sunrise: skip to ringing? No – just stop it
      finish();
    }
  }
}

void start(Phase ph, uint32_t sunMs) {
  phase = ph;
  phaseStart = plat::millis();
  sunriseMs = sunMs;
  lastChime = 0;
  lastFrame = 0;
  if (!wm::exclusive()) wm::beginExclusive(onInput, drawView);
  plat::setBrightness(ph == SUNRISE ? 5 : 100);
  wm::invalidateAll();
}
}  // namespace

// Called about every frame by the desktop loop
static time_t nextAt = 0, sunriseFor = 0, firedFor = 0;   // the next alarm and what was done for it

void alarm_poll() {
  uint32_t ms = plat::millis();
  if (!cfgLoaded) loadCfg();
  if (phase != IDLE) {
    if (phase == SUNRISE) {
      float p = (float)(ms - phaseStart) / sunriseMs;
      if (ms - lastFrame > 1000) {   // brighter and warmer every second
        lastFrame = ms;
        plat::setBrightness(5 + (int)(95 * (p > 1 ? 1 : p)));
        wm::invalidateAll();
      }
      if (p >= 1) {   // the sun is up: ring
        if (!testMode) firedFor = nextAt;
        start(RINGING, 0);
      }
    } else if (phase == RINGING) {
      if (ms - lastChime > 2500) {
        lastChime = ms;
        snd::play(snd::S_ALARM);
        wm::invalidateAll();   // the minute may change
      }
      if (ms - phaseStart > 10 * 60000u) finish();   // nobody there: stop after 10 minutes
    } else if (phase == MORNING && ms - phaseStart > 20000)
      finish();
    return;
  }
  static uint32_t lastCheck = 0;
  if (ms - lastCheck < 1000) return;
  lastCheck = ms;
  if (snoozeUntil && (int32_t)(ms - snoozeUntil) >= 0) {
    snoozeUntil = 0;
    start(RINGING, 0);
    return;
  }
  struct tm t;
  if (!cfg.on || !plat::localTime(&t)) {
    nextAt = 0;
    return;
  }
  time_t nowE = time(nullptr);
  if (nextAt && nowE >= nextAt && firedFor != nextAt) {   // alarm time reached
    firedFor = nextAt;
    start(RINGING, 0);
    return;
  }
  long sec = secondsToNext(t);
  if (sec < 0) {
    nextAt = 0;
    return;
  }
  nextAt = nowE + sec;
  long lead = cfg.sunrise * 60L;
  if (lead > 0 && sec <= lead && sunriseFor != nextAt) {   // time for the sunrise
    sunriseFor = nextAt;
    start(SUNRISE, (uint32_t)lead * 1000);
    phaseStart = ms - (uint32_t)(lead - sec) * 1000;   // joining late: catch up
  }
}

class AlarmApp : public App {
  int down = -1;
  enum { B_ON, B_HUP, B_HDN, B_MUP, B_MDN, B_SUN, B_SNZ, B_TEST, B_DAY0, B_COUNT = B_DAY0 + 7 };

  Rect btn(int i) const {
    int W = clientW();
    switch (i) {
      case B_ON: return Rect(8, 8, 120, 34);
      case B_HUP: return Rect(W / 2 - 150, 54, 70, 30);
      case B_HDN: return Rect(W / 2 - 150, 160, 70, 30);
      case B_MUP: return Rect(W / 2 + 80, 54, 70, 30);
      case B_MDN: return Rect(W / 2 + 80, 160, 70, 30);
      case B_SUN: return Rect(8, clientH() - 46, 150, 38);
      case B_SNZ: return Rect(164, clientH() - 46, 120, 38);
      case B_TEST: return Rect(W - 98, clientH() - 46, 90, 38);
      default: {
        int dw = (W - 16 - 6 * 4) / 7;
        return Rect(8 + (i - B_DAY0) * (dw + 4), 204, dw, 32);
      }
    }
  }

 public:
  void onOpen() override { loadCfg(); }
  uint16_t tickInterval() override { return 1000; }
  void onTick(uint32_t) override { invalidate(Rect(0, 240, clientW(), 60)); }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    int W = clientW();
    // time display
    Rect d(W / 2 - 150, 86, 300, 72);
    c.fillRect(d, 0x0000);
    big::Rot r(c, 4096, 0);
    char t[8];
    snprintf(t, sizeof(t), "%02d:%02d", cfg.h, cfg.m);
    int dh = 60, dw = big::digitsWidth(t, dh);
    big::digits(r, d.x + (d.w - dw) / 2, d.y + 6, t, dh, cfg.on ? hex565(0xF08A24) : hex565(0x705040), hex565(0x1C1410));
    static const char *L[] = {"", "+", "–", "+", "–"};
    for (int i = 0; i < B_COUNT; i++) {
      char l[24];
      if (i == B_ON) snprintf(l, sizeof(l), cfg.on ? "Alarm on" : "Alarm off");
      else if (i == B_SUN) snprintf(l, sizeof(l), cfg.sunrise ? "Sunrise %d min" : "Sunrise off", cfg.sunrise);
      else if (i == B_SNZ) snprintf(l, sizeof(l), "Snooze %d", cfg.snooze);
      else if (i == B_TEST) snprintf(l, sizeof(l), "Test");
      else if (i >= B_DAY0) {
        static const char *D[7] = {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"};
        snprintf(l, sizeof(l), "%s", D[i - B_DAY0]);
      } else snprintf(l, sizeof(l), "%s", L[i]);
      bool pressed = down == i || (i == B_ON && cfg.on) || (i >= B_DAY0 && (cfg.days >> (i - B_DAY0) & 1));
      ui::button(c, btn(i), l, pressed, true);
    }
    // next alarm
    struct tm now;
    char st[64] = "The clock is not set yet (connect Wi-Fi).";
    if (plat::localTime(&now)) {
      long sec = secondsToNext(now);
      if (!cfg.on) snprintf(st, sizeof(st), "The alarm is off.");
      else if (sec < 0) snprintf(st, sizeof(st), "Pick at least one day.");
      else snprintf(st, sizeof(st), "Rings in %ld h %ld min", sec / 3600, sec % 3600 / 60);
    }
    c.textAligned(Rect(8, 246, W - 16, 24), st, font_ui_b, cur.text);
    c.textAligned(Rect(8, 272, W - 16, 22), "Rings while RetroDesk is running.", font_ui, cur.textDim);
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    int hit = -1;
    for (int i = 0; i < B_COUNT; i++)
      if (btn(i).contains(x, y)) hit = i;
    if (e.type == EV_WHEEL && Rect(clientW() / 2 - 150, 86, 300, 72).contains(x, y)) {   // wheel over the time
      int total = cfg.h * 60 + cfg.m + e.wheel * (x < clientW() / 2 ? 60 : 5);
      total = (total % 1440 + 1440) % 1440;
      cfg.h = total / 60, cfg.m = total % 60;
      saveCfg();
      invalidate();
      return;
    }
    if (e.type == EV_DOWN && e.button == BTN_LEFT && hit >= 0) {
      down = hit;
      invalidate();
      return;
    }
    if (e.type != EV_UP || down < 0) return;
    int d = down;
    down = -1;
    if (d == hit) {
      int total = cfg.h * 60 + cfg.m;
      switch (d) {
        case B_ON: cfg.on = !cfg.on; break;
        case B_HUP: total += 60; break;
        case B_HDN: total -= 60; break;
        case B_MUP: total += 5; break;
        case B_MDN: total -= 5; break;
        case B_SUN: cfg.sunrise = cfg.sunrise == 0 ? 5 : cfg.sunrise == 5 ? 10 : cfg.sunrise == 10 ? 15 : cfg.sunrise == 15 ? 30 : 0; break;
        case B_SNZ: cfg.snooze = cfg.snooze == 5 ? 9 : cfg.snooze == 9 ? 10 : cfg.snooze == 10 ? 15 : 5; break;
        case B_TEST:   // a 20-second sunrise, then the chime
          testMode = true;
          start(SUNRISE, 20000);
          break;
        default: cfg.days ^= 1 << (d - B_DAY0);
      }
      if (d == B_HUP || d == B_HDN || d == B_MUP || d == B_MDN) {
        total = (total % 1440 + 1440) % 1440;
        cfg.h = total / 60, cfg.m = total % 60 / 5 * 5 + (d == B_HUP || d == B_HDN ? total % 5 : 0);
      }
      saveCfg();
    }
    invalidate();
  }
};

App *create_alarm() { return new AlarmApp(); }
