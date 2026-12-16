// RetroDesk – input queue with pointer acceleration.
// Producers: Bluetooth task (mouse) and UI task (touch). Consumer: UI task.
#include "input.h"
#include "../system/platform.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>

namespace input {

static const int QN = 64;
static InputEvent q[QN];
static volatile int qHead = 0, qTail = 0;   // protected by plat::lock()
static int W = 600, H = 450;
static float fx = 300, fy = 225;            // precise pointer position
static uint8_t held = 0;
static int spd = 5;
static volatile MouseState mstate = MOUSE_OFF;
static char mname[32] = "";
static volatile uint32_t lastAct = 0;

void begin(int screenW, int screenH) {
  W = screenW;
  H = screenH;
  fx = W / 2;
  fy = H / 2;
  lastAct = plat::millis();
}

// Must be called with the lock held
static void pushLocked(const InputEvent &e) {
  // Merge consecutive moves so a slow UI frame never lags behind the mouse
  if (e.type == EV_MOVE && qHead != qTail) {
    int last = (qHead + QN - 1) % QN;
    if (q[last].type == EV_MOVE) {
      q[last] = e;
      return;
    }
  }
  int n = (qHead + 1) % QN;
  if (n == qTail) return;   // full: drop
  q[qHead] = e;
  qHead = n;
}

static InputEvent make(EvType t, uint8_t btn, bool touch) {
  InputEvent e;
  e.type = t;
  e.button = btn;
  e.buttons = held;
  e.x = (int16_t)fx;
  e.y = (int16_t)fy;
  e.wheel = 0;
  e.touch = touch;
  return e;
}

void mouseReport(int dx, int dy, uint8_t buttons, int wheel) {
  plat::lock();
  lastAct = plat::millis();
  if (dx || dy) {
    // Speed 1..10 maps to 0.4x..2.2x, plus mild acceleration for fast moves
    float v = sqrtf((float)(dx * dx + dy * dy));
    float k = (0.2f + spd * 0.2f) * (1.0f + (v > 3 ? (v - 3) * 0.08f : 0));
    if (k > 4.0f) k = 4.0f;
    fx += dx * k;
    fy += dy * k;
    if (fx < 0) fx = 0;
    if (fy < 0) fy = 0;
    if (fx > W - 1) fx = W - 1;
    if (fy > H - 1) fy = H - 1;
    pushLocked(make(EV_MOVE, 0, false));
  }
  for (uint8_t b = 1; b <= 4; b <<= 1) {
    bool was = held & b, now = buttons & b;
    if (was == now) continue;
    held = now ? (held | b) : (held & ~b);
    pushLocked(make(now ? EV_DOWN : EV_UP, b, false));
  }
  if (wheel) {
    InputEvent e = make(EV_WHEEL, 0, false);
    e.wheel = wheel > 0 ? 1 : -1;
    pushLocked(e);
  }
  plat::unlock();
}

void touchReport(bool down, int x, int y) {
  plat::lock();
  lastAct = plat::millis();
  fx = x;
  fy = y;
  bool was = held & BTN_LEFT;
  if (down && !was) {
    pushLocked(make(EV_MOVE, 0, true));
    held |= BTN_LEFT;
    pushLocked(make(EV_DOWN, BTN_LEFT, true));
  } else if (down) {
    pushLocked(make(EV_MOVE, 0, true));
  } else if (was) {
    held &= ~BTN_LEFT;
    pushLocked(make(EV_UP, BTN_LEFT, true));
  }
  plat::unlock();
}

bool poll(InputEvent &e) {
  plat::lock();
  bool ok = qHead != qTail;
  if (ok) {
    e = q[qTail];
    qTail = (qTail + 1) % QN;
  }
  plat::unlock();
  return ok;
}

int x() { return (int)fx; }
int y() { return (int)fy; }
uint8_t buttons() { return held; }
void warp(int nx, int ny) {
  plat::lock();
  fx = nx;
  fy = ny;
  plat::unlock();
}
void setSpeed(int s) { spd = s < 1 ? 1 : s > 10 ? 10 : s; }
int speed() { return spd; }
void setMouseState(MouseState s, const char *name) {
  mstate = s;
  if (name) {
    strncpy(mname, name, sizeof(mname) - 1);
    mname[sizeof(mname) - 1] = 0;
  }
}
MouseState mouseState() { return mstate; }
const char *mouseName() { return mname; }
uint32_t lastActivity() { return lastAct; }

}  // namespace input
