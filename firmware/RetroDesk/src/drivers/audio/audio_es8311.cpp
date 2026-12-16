// RetroDesk – speaker driver for the Waveshare ESP32-C6-Touch-AMOLED-2.16: ES8311 codec over I2C
// (address 0x18) and I2S (MCLK 19, BCLK 20, WS 22, DOUT 23). The register sequence follows
// Espressif's esp_codec_dev ES8311 driver (slave mode, MCLK = 256 x 16 kHz, DAC only), the same
// setup Waveshare's audio example for this board uses. The board has no separate amplifier pin.
#include "../../config/board.h"
#include "../../core/audio/sound.h"

#if defined(ARDUINO) && defined(RD_BOARD_C6_AMOLED_216)
#include <Arduino.h>
#include <driver/i2s_std.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "../board_c6/c6_board.h"
#include "../board_c6/i2c_bsp.h"

namespace {
const int PIN_MCLK = 19, PIN_BCLK = 20, PIN_WS = 22, PIN_DOUT = 23;
const uint8_t ES8311_ADDR = 0x18;
const int FRAMES = 160;   // 10 ms per block

i2s_chan_handle_t tx = nullptr;
i2c_master_dev_handle_t dev = nullptr;

bool wr(uint8_t reg, uint8_t v) { return c6::bus().i2c_write_buff(dev, reg, &v, 1) == 0; }
uint8_t rd(uint8_t reg) {
  uint8_t v = 0;
  c6::bus().i2c_read_buff(dev, reg, &v, 1);
  return v;
}

bool codecInit() {
  i2c_device_config_t cfg = {};
  cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  cfg.device_address = ES8311_ADDR;
  cfg.scl_speed_hz = 400000;
  if (i2c_master_bus_add_device(c6::bus().Get_I2cBusHandle(), &cfg, &dev) != ESP_OK) return false;
  // open()
  wr(0x44, 0x08);   // better I2C noise immunity; written twice, the first write can fail
  bool ok = wr(0x44, 0x08);
  if (!ok) return false;   // no codec answering
  wr(0x01, 0x30);
  wr(0x02, 0x00);
  wr(0x03, 0x10);
  wr(0x16, 0x24);
  wr(0x04, 0x10);
  wr(0x05, 0x00);
  wr(0x0B, 0x00);
  wr(0x0C, 0x00);
  wr(0x10, 0x1F);
  wr(0x11, 0x7F);
  wr(0x00, 0x80);
  wr(0x00, rd(0x00) & 0xBF);   // slave mode
  wr(0x01, 0x3F & 0x7F);       // clocks on, MCLK from the MCLK pin, not inverted
  wr(0x06, rd(0x06) & ~0x20);  // SCLK not inverted
  wr(0x13, 0x10);
  wr(0x1B, 0x0A);
  wr(0x1C, 0x6A);
  wr(0x44, 0x58);
  // set_fs(): 16 bit, normal I2S, 16 kHz with MCLK 4.096 MHz (pre_div 1, mult 1, osr 0x10/0x20)
  wr(0x09, (rd(0x09) | 0x0C) & 0xFC);
  wr(0x0A, (rd(0x0A) | 0x0C) & 0xFC);
  wr(0x02, (rd(0x02) & 0x07) | (0 << 5) | (0 << 3));
  wr(0x05, 0x00);
  wr(0x03, (rd(0x03) & 0x80) | (0 << 6) | 0x10);
  wr(0x04, (rd(0x04) & 0x80) | 0x20);
  wr(0x07, (rd(0x07) & 0xC0) | 0x00);
  wr(0x08, 0xFF);
  wr(0x06, (rd(0x06) & 0xE0) | (0x04 - 1));
  // start(): DAC on, ADC off
  wr(0x00, 0x80 & 0xBF);
  wr(0x01, 0x3F & 0x7F);
  wr(0x09, rd(0x09) & 0xBF);        // DAC serial port on
  wr(0x0A, (rd(0x0A) & 0xBF) | 0x40);   // ADC serial port off
  wr(0x17, 0xBF);
  wr(0x0E, 0x02);
  wr(0x12, 0x00);
  wr(0x14, 0x1A & ~0x40);
  wr(0x0D, 0x01);
  wr(0x15, 0x40);
  wr(0x37, 0x08);
  wr(0x45, 0x00);
  wr(0x32, 0xBF);                   // DAC volume 0 dB; the volume is set in software
  wr(0x31, rd(0x31) & 0x9F);        // unmute
  return true;
}

void audioTask(void *) {
  static int16_t buf[FRAMES * 2];
  for (;;) {
    snd::render(buf, FRAMES);
    size_t written = 0;
    i2s_channel_write(tx, buf, sizeof(buf), &written, portMAX_DELAY);
  }
}
}  // namespace

namespace snd {
bool hwBegin() {
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  cc.dma_desc_num = 3;
  cc.dma_frame_num = FRAMES;
  cc.auto_clear = true;   // silence if the task is ever late
  if (i2s_new_channel(&cc, &tx, nullptr) != ESP_OK) return false;
  i2s_std_config_t sc = {};
  sc.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE);
  sc.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  sc.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  sc.gpio_cfg.mclk = (gpio_num_t)PIN_MCLK;
  sc.gpio_cfg.bclk = (gpio_num_t)PIN_BCLK;
  sc.gpio_cfg.ws = (gpio_num_t)PIN_WS;
  sc.gpio_cfg.dout = (gpio_num_t)PIN_DOUT;
  sc.gpio_cfg.din = I2S_GPIO_UNUSED;
  if (i2s_channel_init_std_mode(tx, &sc) != ESP_OK || i2s_channel_enable(tx) != ESP_OK) {
    i2s_del_channel(tx);
    tx = nullptr;
    return false;
  }
  // the codec needs MCLK running before it is configured
  if (!codecInit()) {
    Serial.println("[snd] ES8311 not found");
    i2s_channel_disable(tx);
    i2s_del_channel(tx);
    tx = nullptr;
    return false;
  }
  return xTaskCreate(audioTask, "audio", 3072, nullptr, 3, nullptr) == pdPASS;
}
}  // namespace snd

#elif defined(ARDUINO)
// Other boards: no speaker driver yet
namespace snd {
bool hwBegin() { return false; }
}
#endif
