// RetroDesk – FlipTimer: a Pomodoro timer you control by turning the board.
// In the window: buttons for Focus / Break / Long break, pause and reset.
// "Flip mode" (full screen) uses the motion sensor: stand the board on its bottom edge to focus,
// on its right edge for a short break, on its left edge for a long break; the picture turns with
// it. Lying flat pauses, face down pauses and silences. Click / tap or the middle button leaves.
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/ui/bigtext.h"
#include "../../core/gfx/screen.h"
#include "../../core/audio/sound.h"
#include "../../core/system/motion.h"
#include "../../core/system/platform.h"
#include <math.h>
#include <stdio.h>
#include <time.h>

using theme::cur;

class FlipTimerApp : public App {
  enum Mode { FOCUS, BREAK, LONGBREAK, MODES };
  static constexpr const char *NAMES[MODES] = {"Focus", "Break", "Long break"};
  int minutes[MODES] = {25, 5, 15};
  Mode mode = FOCUS;
  bool running = false;
  uint32_t leftMs = 25 * 60000u, lastTick = 0;
  int sessions = 0;   // focus sessions finished today
  int down = -1;
  // flip mode
  bool full = false;
  int rot = 0, pendingRot = -1, pose = 0;   // pose: 0 upright, 1 flat, 2 face down
  uint32_t poseSince = 0;
  int rings = 0;   // remaining "done" chimes
  uint32_t nextRing = 0;
  enum { B_FOCUS, B_BREAK, B_LONG, B_START, B_RESET, B_FLIP, B_COUNT };

  Rect btn(int i) const {
    int w = (clientW() - 8 - 2 * 6) / 3;
    if (i < 3) return Rect(4 + i * (w + 6), 4, w, 34);
    return Rect(4 + (i - 3) * (w + 6), clientH() - 42, w, 36);
  }
  static uint16_t modeColor(Mode m) { return m == FOCUS ? hex565(0xE0383C) : m == BREAK ? hex565(0x3CB043) : hex565(0x2F6FDB); }

  int today() const {
    time_t t = time(nullptr);
    struct tm tmv;
    localtime_r(&t, &tmv);
    return (tmv.tm_year + 1900) * 1000 + tmv.tm_yday;
  }
  void loadStats() {
    sessions = plat::getInt("ftDay", 0) == today() ? plat::getInt("ftCnt", 0) : 0;
    minutes[FOCUS] = plat::getInt("ftFocus", 25);
  }
  void addSession() {
    sessions++;
    plat::setInt("ftDay", today());
    plat::setInt("ftCnt", sessions);
  }

  void setMode(Mode m, bool start) {
    mode = m;
    leftMs = minutes[m] * 60000u;
    running = start;
    lastTick = plat::millis();
    rings = 0;
    refresh();
  }
  void refresh() {
    if (full) wm::invalidateAll();
    else invalidate();
  }

  // ---- flip mode ----
  void readPose(uint32_t now) {
    float x, y, z;
    if (!motion::read(x, y, z)) return;
    int p, r = rot;
    if (z > 0.75f) p = 1;
    else if (z < -0.75f) p = 2;
    else {
      p = 0;
      float dx = -x, dy = -y;   // the edge that points down
      if (fabsf(dy) >= fabsf(dx)) r = dy > 0 ? 0 : 2;
      else r = dx > 0 ? 3 : 1;
    }
    int key = p * 4 + (p == 0 ? r : 0);
    if (key != pendingRot) {   // wait until the board stays still in a new pose
      pendingRot = key;
      poseSince = now;
      return;
    }
    if (now - poseSince < 600 || (p == pose && (p != 0 || r == rot))) return;
    pose = p;
    if (p == 0) {
      rot = r;
      Mode m = r == 0 ? FOCUS : r == 3 ? BREAK : r == 1 ? LONGBREAK : mode;
      if (r == 2) running = false;   // standing on its head: pause
      else if (m != mode || !running) {
        if (m != mode || leftMs == 0) setMode(m, true);
        else running = true;
        snd::play(snd::S_CLICK);
      }
    } else {
      running = false;
      if (p == 2) rings = 0;   // face down: quiet
    }
    lastTick = now;
    wm::invalidateAll();
  }

  void drawFull(Canvas &c) {
    int S = screen::width() < screen::height() ? screen::width() : screen::height();
    c.fillRect(c.clip(), 0x0000);
    big::Rot r(c, S, rot);
    uint16_t col = modeColor(mode), dim = hex565(0x202020);
    if (!running) col = blend565(col, 0x0000, 110);
    // progress ring: 60 dots, lit ones show the time left
    float frac = (float)leftMs / (minutes[mode] * 60000.0f);
    int lit = (int)ceilf(frac * 60);
    for (int i = 0; i < 60; i++) {
      float a = i * 6.2831853f / 60 - 1.5707963f;
      int x = S / 2 + (int)(cosf(a) * S * 0.42f), y = S / 2 + (int)(sinf(a) * S * 0.42f);
      r.fillCircle(x, y, i % 5 == 0 ? 7 : 5, i < lit ? col : dim);
    }
    char t[16];
    unsigned sec = (leftMs + 999) / 1000;
    snprintf(t, sizeof(t), "%02u:%02u", sec / 60 % 100, sec % 60);
    int h = S * 22 / 100, w = big::digitsWidth(t, h);
    big::digits(r, (S - w) / 2, (S - h) / 2, t, h, rings ? (plat::millis() / 300 % 2 ? col : 0xFFFF) : col, hex565(0x141414));
    const char *label = rings ? "DONE!" : !running ? (pose == 2 ? "QUIET" : "PAUSED") : mode == FOCUS ? "FOCUS" : mode == BREAK ? "BREAK" : "LONG BREAK";
    int sc = S / 120;
    big::text(r, (S - big::textWidth(label, sc)) / 2, S / 2 - h / 2 - 12 * sc, label, sc, 0xFFFF);
    // finished sessions today as dots under the time
    int n = sessions > 8 ? 8 : sessions;
    for (int i = 0; i < n; i++) r.fillCircle(S / 2 - (n - 1) * 10 + i * 20, S / 2 + h / 2 + 30, 6, hex565(0xE0383C));
    if (!motion::calibrated()) {
      const char *m = "CALIBRATE IN LEVEL";
      big::text(r, (S - big::textWidth(m, 2)) / 2, S - 70, m, 2, hex565(0x808080));
    }
  }
  void enterFull() {
    if (full) return;
    full = true;
    pendingRot = -1;
    int wid = win->id;
    wm::beginExclusive(
        [wid](const InputEvent &e) {
          Window *w = wm::findWindow(wid);
          if (!w) return wm::endExclusive();
          if (e.type == EV_DOWN) ((FlipTimerApp *)w->app)->exitFull();
        },
        [wid](Canvas &c) {
          if (Window *w = wm::findWindow(wid)) ((FlipTimerApp *)w->app)->drawFull(c);
        });
  }

 public:
  void exitFull() {
    if (!full) return;
    full = false;
    rot = 0;
    wm::endExclusive();
    invalidate();
  }

  void onOpen() override {
    loadStats();
    setMode(FOCUS, false);
  }
  bool onClose() override {
    if (full) exitFull();
    return true;
  }
  bool onBack() override {
    if (full) {
      exitFull();
      return true;
    }
    return false;
  }
  uint16_t tickInterval() override { return 100; }
  void onTick(uint32_t now) override {
    if (full && motion::available()) readPose(now);
    if (running) {
      uint32_t d = now - lastTick;
      lastTick = now;
      unsigned before = (leftMs + 999) / 1000;
      leftMs = d >= leftMs ? 0 : leftMs - d;
      if (leftMs == 0) {
        running = false;
        if (mode == FOCUS) addSession();
        rings = 3;
        nextRing = now;
      }
      if ((leftMs + 999) / 1000 != before) refresh();
    } else
      lastTick = now;
    if (rings && now >= nextRing) {
      snd::play(snd::S_TIMER);
      rings--;
      nextRing = now + 1600;
      refresh();
      if (!rings) {   // after the last chime: suggest the next step
        Mode next = mode == FOCUS ? (sessions % 4 == 0 ? LONGBREAK : BREAK) : FOCUS;
        mode = next;
        leftMs = minutes[next] * 60000u;
        refresh();
      }
    }
    if (rings && full) wm::invalidateAll();   // blinking digits
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    static const char *L[B_COUNT] = {"Focus", "Break", "Long", "", "Reset", "Flip mode"};
    for (int i = 0; i < B_COUNT; i++) {
      char lbl[24];
      if (i < 3) snprintf(lbl, sizeof(lbl), "%s %d", L[i], minutes[i]);
      else if (i == B_START) snprintf(lbl, sizeof(lbl), "%s", running ? "Pause" : "Start");
      else snprintf(lbl, sizeof(lbl), "%s", L[i]);
      ui::button(c, btn(i), lbl, down == i || (i < 3 && i == mode), i != B_FLIP || motion::available());
    }
    // the dial
    Rect a(4, 44, clientW() - 8, clientH() - 44 - 48);
    c.fillRect(a, 0x0000);
    if (!cur.flat) ui::bevel(c, a, false);
    int cx = a.x + a.w / 2, cy = a.y + a.h / 2, R = (a.h < a.w ? a.h : a.w) / 2 - 16;
    uint16_t col = modeColor(mode);
    float frac = (float)leftMs / (minutes[mode] * 60000.0f);
    int lit = (int)ceilf(frac * 60);
    for (int i = 0; i < 60; i++) {
      float ang = i * 6.2831853f / 60 - 1.5707963f;
      c.fillCircle(cx + (int)(cosf(ang) * R), cy + (int)(sinf(ang) * R), i % 5 == 0 ? 4 : 3, i < lit ? (running ? col : blend565(col, 0, 120)) : hex565(0x2A2A2A));
    }
    char t[16];
    unsigned sec = (leftMs + 999) / 1000;
    snprintf(t, sizeof(t), "%02u:%02u", sec / 60 % 100, sec % 60);
    big::Rot r(c, 4096, 0);
    int h = R * 2 / 3, w = big::digitsWidth(t, h);
    big::digits(r, cx - w / 2, cy - h / 2, t, h, rings && plat::millis() / 300 % 2 ? 0x0000 : col, hex565(0x161616));
    c.textAligned(Rect(a.x, cy - h / 2 - 34, a.w, 24), rings ? "Time's up!" : running ? NAMES[mode] : "Paused", font_ui, 0xFFFF);
    char st[40];
    snprintf(st, sizeof(st), "%d focus session%s today", sessions, sessions == 1 ? "" : "s");
    c.textAligned(Rect(a.x, cy + h / 2 + 10, a.w, 24), st, font_ui, hex565(0xA0A0A0));
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    int hit = -1;
    for (int i = 0; i < B_COUNT; i++)
      if (btn(i).contains(x, y)) hit = i;
    if (e.type == EV_DOWN && e.button == BTN_LEFT && hit >= 0) {
      down = hit;
      invalidate();
    } else if (e.type == EV_DOWN && e.button == BTN_RIGHT && hit == B_FOCUS) {
      // right-click the Focus button: 25 or 50 minutes
      minutes[FOCUS] = minutes[FOCUS] == 25 ? 50 : 25;
      plat::setInt("ftFocus", minutes[FOCUS]);
      if (mode == FOCUS && !running) setMode(FOCUS, false);
      invalidate();
    } else if (e.type == EV_UP && down >= 0) {
      int d = down;
      down = -1;
      invalidate();
      if (d != hit) return;
      if (d < 3) setMode((Mode)d, true);
      else if (d == B_START) {
        if (leftMs == 0) setMode(mode, true);
        else running = !running;
        rings = 0;
        lastTick = plat::millis();
        invalidate();
      } else if (d == B_RESET) setMode(mode, false);
      else if (d == B_FLIP && motion::available()) enterFull();
    }
  }
};

App *create_fliptimer() { return new FlipTimerApp(); }
