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
}  // namespace display
