// RetroDesk – input events (Bluetooth mouse, touch screen) and the pointer position
#pragma once
#include <stdint.h>

enum EvType : uint8_t { EV_MOVE, EV_DOWN, EV_UP, EV_WHEEL };
enum MouseBtn : uint8_t { BTN_NONE = 0, BTN_LEFT = 1, BTN_RIGHT = 2, BTN_MIDDLE = 4 };

struct InputEvent {
  EvType type;
  uint8_t button;   // for DOWN/UP: which button (MouseBtn)
  uint8_t buttons;  // all buttons held after the event
  int16_t x, y;     // pointer position (screen)
  int8_t wheel;     // for WHEEL: +1 = up / away from user
  bool touch;       // event comes from the touch screen
};

namespace input {
void begin(int screenW, int screenH);
// Called by drivers (any task): relative mouse report
void mouseReport(int dx, int dy, uint8_t buttons, int wheel);
// Called by the touch driver: absolute position, finger down/up
void touchReport(bool down, int x, int y);
// Called by the UI loop
bool poll(InputEvent &e);
int x();
int y();
uint8_t buttons();
void warp(int x, int y);
void setSpeed(int speed);   // 1..10, 5 = default
int speed();
// Mouse connection state (for the tray icon and the boot screen)
enum MouseState : uint8_t { MOUSE_OFF, MOUSE_SEARCHING, MOUSE_CONNECTING, MOUSE_CONNECTED };
void setMouseState(MouseState s, const char *name = nullptr);
MouseState mouseState();
const char *mouseName();
uint32_t lastActivity();    // millis() of the last input (screen saver)
}  // namespace input
