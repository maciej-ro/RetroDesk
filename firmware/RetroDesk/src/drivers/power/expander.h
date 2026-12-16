// RetroDesk – TCA9554-type I2C IO expander ("EXIO" pins on Waveshare boards)
#pragma once
#include <stdint.h>

namespace expander {
bool begin(uint8_t addr);
void pinMode(int pin, bool output);
void write(int pin, bool high);
bool present();
}  // namespace expander
