// RetroDesk – QMI8658 accelerometer on the Waveshare ESP32-C6-Touch-AMOLED-2.16 (I2C 0x6B).
// Only the accelerometer is used (±4 g, 125 Hz); the gyroscope stays off to save power.
#include "../../config/board.h"
#include "../../core/system/motion.h"

#if defined(ARDUINO) && defined(RD_BOARD_C6_AMOLED_216)
#include <Arduino.h>
#include "../board_c6/c6_board.h"
#include "../board_c6/i2c_bsp.h"

namespace motion {
static i2c_master_dev_handle_t dev = nullptr;

bool hwBegin() {
  i2c_device_config_t cfg = {};
  cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  cfg.device_address = 0x6B;
  cfg.scl_speed_hz = 400000;
  if (i2c_master_bus_add_device(c6::bus().Get_I2cBusHandle(), &cfg, &dev) != ESP_OK) return false;
  uint8_t who = 0;
  if (c6::bus().i2c_read_buff(dev, 0x00, &who, 1) != 0 || who != 0x05) {
    Serial.printf("[motion] QMI8658 not found (0x%02X)\n", who);
    return false;
  }
  uint8_t v = 0x60;   // CTRL1: register address auto-increment
  c6::bus().i2c_write_buff(dev, 0x02, &v, 1);
  v = (0x01 << 4) | 0x06;   // CTRL2: ±4 g, 125 Hz
  c6::bus().i2c_write_buff(dev, 0x03, &v, 1);
  v = 0x01;   // CTRL7: accelerometer on
  c6::bus().i2c_write_buff(dev, 0x08, &v, 1);
  Serial.println("[motion] QMI8658 ready");
  return true;
}

bool hwRead(float raw[3]) {
  uint8_t b[6];
  if (!dev || c6::bus().i2c_read_buff(dev, 0x35, b, 6) != 0) return false;
  for (int i = 0; i < 3; i++) raw[i] = (int16_t)((b[i * 2 + 1] << 8) | b[i * 2]) / 8192.0f;
  return true;
}
}  // namespace motion

#elif defined(ARDUINO)
namespace motion {
bool hwBegin() { return false; }
bool hwRead(float *) { return false; }
}  // namespace motion
#endif
