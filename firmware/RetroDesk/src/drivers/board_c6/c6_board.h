// RetroDesk – ESP32-C6-Touch-AMOLED-2.16: shared I2C bus (PMIC, touch, RTC, IMU, codec)
#pragma once
#include "i2c_bsp.h"
namespace c6 {
I2cMasterBus &bus();
}
