// RetroDesk – display driver interface (implemented in drivers/display or by the simulator)
#pragma once
#include <stdint.h>

namespace display {
bool begin();                 // init the panel, returns false on failure
int width();                  // logical (rotated) size
int height();
// Send a block of RGB565 pixels (native byte order). x, y, w and h are even (AMOLED panels need it).
// The transfer may continue in the background: the buffer must stay untouched until the
// next push() or sync() returns. push() may change the bytes in px (byte swap).
void push(int x, int y, int w, int h, uint16_t *px);
void sync();                  // wait until the last transfer has finished
void setBrightness(uint8_t pct);   // 0..100
const char *name();

// On the ESP32-C6 board the SD card shares the display's SPI bus. Code that touches the card
// from a background task (player, recorder, web panel) must hold the bus: lockBus() waits until
// the display's transfer has finished and keeps new transfers out until unlockBus().
// Recursive (the same task may lock again). No-op on boards with separate buses.
void lockBus();
void unlockBus();
struct BusGuard {
  BusGuard() { lockBus(); }
  ~BusGuard() { unlockBus(); }
  BusGuard(const BusGuard &) = delete;
  BusGuard &operator=(const BusGuard &) = delete;
};
}  // namespace display
