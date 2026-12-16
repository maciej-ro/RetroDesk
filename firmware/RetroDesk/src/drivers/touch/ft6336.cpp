// RetroDesk – FT6336 touch driver (I2C 0x38). Registers: 0x02 = number of points, 0x03.. = P1 XH XL YH YL
#include "../../config/board.h"
#if defined(ARDUINO) && defined(RD_TOUCH_FT6336)
#include "touch.h"
#include "../../config/board.h"
#include "../../core/input/input.h"
#include "../power/expander.h"
#include <Wire.h>

namespace touch {
static bool ok = false, wasDown = false;
static uint32_t lastPoll = 0;

bool begin() {
#if defined(RD_TOUCH_RST_EXIO)
  expander::pinMode(RD_TOUCH_RST_EXIO, true);
  expander::write(RD_TOUCH_RST_EXIO, false);
  delay(10);
  expander::write(RD_TOUCH_RST_EXIO, true);
  delay(60);
#elif RD_TOUCH_RST >= 0
  pinMode(RD_TOUCH_RST, OUTPUT);
  digitalWrite(RD_TOUCH_RST, LOW);
  delay(10);
  digitalWrite(RD_TOUCH_RST, HIGH);
  delay(60);
#endif
  Wire.beginTransmission(RD_TOUCH_ADDR);
  ok = Wire.endTransmission() == 0;
  return ok;
}

bool present() { return ok; }

void poll() {
  if (!ok || millis() - lastPoll < 15) return;
  lastPoll = millis();
  uint8_t d[5];
  Wire.beginTransmission(RD_TOUCH_ADDR);
  Wire.write(0x02);
  if (Wire.endTransmission(false) != 0) return;
  if (Wire.requestFrom(RD_TOUCH_ADDR, 5) != 5) return;
  for (int i = 0; i < 5; i++) d[i] = Wire.read();
  bool down = (d[0] & 0x0F) > 0;
  int tx = ((d[1] & 0x0F) << 8) | d[2];
  int ty = ((d[3] & 0x0F) << 8) | d[4];
  int x = tx, y = ty;
  if (RD_TOUCH_SWAP_XY) { x = ty; y = tx; }
  if (RD_TOUCH_INVERT_X) x = RD_SCREEN_W - 1 - x;
  if (RD_TOUCH_INVERT_Y) y = RD_SCREEN_H - 1 - y;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (x >= RD_SCREEN_W) x = RD_SCREEN_W - 1;
  if (y >= RD_SCREEN_H) y = RD_SCREEN_H - 1;
  if (down || wasDown) input::touchReport(down, x, y);
  wasDown = down;
}
}  // namespace touch
#endif
