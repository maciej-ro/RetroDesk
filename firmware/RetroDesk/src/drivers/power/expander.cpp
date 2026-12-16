// RetroDesk – TCA9554 driver (registers: 0 input, 1 output, 2 polarity, 3 config; 1 = input)
#include "../../config/board.h"
#if defined(ARDUINO) && defined(RD_EXPANDER_ADDR)
#include "expander.h"
#include <Wire.h>

namespace expander {
static uint8_t addr = 0x20, outReg = 0x00, cfgReg = 0xFF;
static bool ok = false;

static void wr(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(v);
  Wire.endTransmission();
}

bool begin(uint8_t a) {
  addr = a;
  Wire.beginTransmission(addr);
  ok = Wire.endTransmission() == 0;
  if (ok) {
    wr(1, outReg);
    wr(3, cfgReg);
  }
  return ok;
}
bool present() { return ok; }
void pinMode(int pin, bool output) {
  if (!ok || pin < 0 || pin > 7) return;
  cfgReg = output ? (cfgReg & ~(1 << pin)) : (cfgReg | (1 << pin));
  wr(3, cfgReg);
}
void write(int pin, bool high) {
  if (!ok || pin < 0 || pin > 7) return;
  outReg = high ? (outReg | (1 << pin)) : (outReg & ~(1 << pin));
  wr(1, outReg);
}
}  // namespace expander
#endif
