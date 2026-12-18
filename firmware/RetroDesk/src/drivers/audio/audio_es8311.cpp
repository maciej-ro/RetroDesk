// RetroDesk – audio driver for the Waveshare ESP32-C6-Touch-AMOLED-2.16.
// Speaker: ES8311 codec over I2C (address 0x18) and I2S (MCLK 19, BCLK 20, WS 22, DOUT 23).
// Microphone: ES7210 ADC over I2C (address 0x40), data on I2S DIN 21, same clocks (full duplex).
// The register sequences follow Espressif's esp_codec_dev drivers (both chips in slave mode,
// MCLK = 256 x 16 kHz, 16-bit standard I2S), the same chips Waveshare's audio example uses.
// The board has no separate amplifier pin.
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
const int PIN_DIN = 21;
const uint8_t ES8311_ADDR = 0x18, ES7210_ADDR = 0x40;
const int FRAMES = 160;   // 10 ms per block

i2s_chan_handle_t tx = nullptr, rx = nullptr;
i2c_master_dev_handle_t dev = nullptr, micDev = nullptr;
bool micOk = false, micOn = false;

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

// ---- ES7210 microphone ADC ----
bool mw(uint8_t reg, uint8_t v) { return c6::bus().i2c_write_buff(micDev, reg, &v, 1) == 0; }
uint8_t mr(uint8_t reg) {
  uint8_t v = 0;
  c6::bus().i2c_read_buff(micDev, reg, &v, 1);
  return v;
}
uint8_t micClockReg = 0x3F;
uint8_t MIC_GAIN = 10;   // 30 dB (3 dB steps)

void micSelect() {   // MIC1 and MIC2 on SDOUT1 (left / right), no TDM
  for (int i = 0; i < 4; i++) mw(0x43 + i, mr(0x43 + i) & ~0x10);
  mw(0x4B, 0xFF);
  mw(0x4C, 0xFF);
  mw(0x01, mr(0x01) & ~0x0B);
  mw(0x4B, 0x00);
  mw(0x43, (mr(0x43) & 0xE0) | 0x10 | MIC_GAIN);
  mw(0x44, (mr(0x44) & 0xE0) | 0x10 | MIC_GAIN);
  mw(0x12, 0x00);
}

bool micInit() {
  i2c_device_config_t cfg = {};
  cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  cfg.device_address = ES7210_ADDR;
  cfg.scl_speed_hz = 400000;
  if (i2c_master_bus_add_device(c6::bus().Get_I2cBusHandle(), &cfg, &micDev) != ESP_OK) return false;
  if (!mw(0x00, 0xFF)) return false;   // no ADC answering
  mw(0x00, 0x41);
  mw(0x01, 0x3F);
  mw(0x09, 0x30);
  mw(0x0A, 0x30);
  mw(0x23, 0x2A);
  mw(0x22, 0x0A);
  mw(0x20, 0x0A);
  mw(0x21, 0x2A);
  mw(0x08, mr(0x08) & ~0x01);   // slave mode
  mw(0x40, 0x43);
  mw(0x41, 0x70);               // mic bias 2.87 V
  mw(0x42, 0x70);
  mw(0x07, 0x20);
  mw(0x02, 0xC1);
  micSelect();
  mw(0x11, (mr(0x11) & 0x1F) | 0x60);   // 16 bit
  mw(0x11, mr(0x11) & 0xFC);            // standard I2S
  micClockReg = mr(0x01);
  // power down until an app needs the microphone
  for (uint8_t r = 0x47; r <= 0x4C; r++) mw(r, 0xFF);
  mw(0x40, 0xC0);
  mw(0x01, 0x7F);
  mw(0x06, 0x07);
  return true;
}

void micPower(bool on) {
  if (on) {
    mw(0x01, micClockReg);
    mw(0x06, 0x00);
    mw(0x40, 0x43);
    for (uint8_t r = 0x47; r <= 0x4A; r++) mw(r, 0x08);
    micSelect();
    mw(0x40, 0x43);
    mw(0x00, 0x71);
    mw(0x00, 0x41);
  } else {
    for (uint8_t r = 0x47; r <= 0x4C; r++) mw(r, 0xFF);
    mw(0x40, 0xC0);
    mw(0x01, 0x7F);
    mw(0x06, 0x07);
  }
}

// Sample rate change (music): the codec's DAC oversampling differs above 16 kHz (Espressif's
// coefficient table: dac_osr 0x20 up to 16 kHz, 0x10 above); MCLK stays 256 x fs.
int curRate = snd::SAMPLE_RATE;
void setRate(int r) {
  i2s_channel_disable(tx);
  i2s_std_clk_config_t clk = I2S_STD_CLK_DEFAULT_CONFIG((uint32_t)r);
  clk.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  esp_err_t e = i2s_channel_reconfig_std_clock(tx, &clk);
  wr(0x04, (rd(0x04) & 0x80) | (r > 16000 ? 0x10 : 0x20));
  i2s_channel_enable(tx);
  curRate = r;
  Serial.printf("[snd] output %d Hz%s\n", r, e == ESP_OK ? "" : " (clock change failed)");
}

void audioTask(void *) {
  static int16_t buf[FRAMES * 2];
  for (;;) {
    int r = snd::outputRate();
    if (r != curRate) setRate(r);
    snd::renderOut(buf, FRAMES, r);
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
  if (i2s_new_channel(&cc, &tx, &rx) != ESP_OK) return false;   // full duplex: speaker and microphone
  i2s_std_config_t sc = {};
  sc.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE);
  sc.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  sc.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  sc.gpio_cfg.mclk = (gpio_num_t)PIN_MCLK;
  sc.gpio_cfg.bclk = (gpio_num_t)PIN_BCLK;
  sc.gpio_cfg.ws = (gpio_num_t)PIN_WS;
  sc.gpio_cfg.dout = (gpio_num_t)PIN_DOUT;
  sc.gpio_cfg.din = (gpio_num_t)PIN_DIN;
  if (i2s_channel_init_std_mode(tx, &sc) != ESP_OK || i2s_channel_init_std_mode(rx, &sc) != ESP_OK || i2s_channel_enable(tx) != ESP_OK) {
    i2s_del_channel(tx);
    i2s_del_channel(rx);
    tx = rx = nullptr;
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
  micOk = micInit();
  Serial.printf("[snd] microphone %s\n", micOk ? "ES7210 ready" : "not found");
  return xTaskCreate(audioTask, "audio", 3072, nullptr, 5, nullptr) == pdPASS;
}

bool micAvailable() { return micOk; }
bool micActive() { return micOn; }

// A capture task fills a ring buffer, so apps can read without waiting.
static const int RING = 8192;
static int16_t *ring = nullptr;
static volatile uint32_t ringHead = 0, ringTail = 0;
static TaskHandle_t micTask = nullptr;
static volatile bool micRun = false;

static void micLoop(void *) {
  static int16_t buf[256 * 2];
  while (micRun) {
    size_t n = 0;
    if (i2s_channel_read(rx, buf, sizeof(buf), &n, pdMS_TO_TICKS(100)) != ESP_OK || n == 0) continue;
    int frames = n / 4;
    // MIC1 left, MIC2 right: keep the louder channel (only one may be fitted)
    int64_t eL = 0, eR = 0;
    for (int i = 0; i < frames; i++) {
      eL += (int32_t)buf[i * 2] * buf[i * 2];
      eR += (int32_t)buf[i * 2 + 1] * buf[i * 2 + 1];
    }
    int ch = eR > eL ? 1 : 0;
    for (int i = 0; i < frames; i++) {
      ring[ringHead % RING] = buf[i * 2 + ch];
      ringHead = ringHead + 1;
    }
    if (ringHead - ringTail > RING) ringTail = ringHead - RING;   // drop the oldest samples
  }
  micTask = nullptr;
  vTaskDelete(nullptr);
}

bool micStart() {
  if (!micOk) return false;
  if (micOn) return true;
  if (streaming()) return false;   // the music runs the clocks at its own rate
  if (!ring) ring = (int16_t *)malloc(RING * 2);
  if (!ring) return false;
  micPower(true);
  if (i2s_channel_enable(rx) != ESP_OK) return false;
  ringHead = 0;
  ringTail = 0;
  micRun = true;
  if (xTaskCreate(micLoop, "mic", 3072, nullptr, 2, &micTask) != pdPASS) {
    micRun = false;
    i2s_channel_disable(rx);
    return false;
  }
  micOn = true;
  return true;
}
int micRead(int16_t *mono, int maxSamples, int timeoutMs) {
  if (!micOn) return 0;
  uint32_t t0 = millis();
  while ((int)(ringHead - ringTail) < maxSamples && (int)(millis() - t0) < timeoutMs) delay(2);
  int n = ringHead - ringTail;
  if (n > maxSamples) n = maxSamples;
  for (int i = 0; i < n; i++) mono[i] = ring[(ringTail + i) % RING];
  ringTail = ringTail + n;
  return n;
}
void micGain(int db) {
  int code = db / 3;
  MIC_GAIN = code < 0 ? 0 : code > 12 ? 12 : code;
  if (!micOk) return;
  mw(0x43, (mr(0x43) & 0xE0) | 0x10 | MIC_GAIN);
  mw(0x44, (mr(0x44) & 0xE0) | 0x10 | MIC_GAIN);
}
void micStop() {
  if (!micOn) return;
  micRun = false;
  while (micTask) delay(5);
  i2s_channel_disable(rx);
  micPower(false);
  micOn = false;
}
}  // namespace snd

#elif defined(ARDUINO)
// Other boards: no speaker driver yet
namespace snd {
bool hwBegin() { return false; }
bool micAvailable() { return false; }
bool micActive() { return false; }
void micGain(int) {}
bool micStart() { return false; }
int micRead(int16_t *, int, int) { return 0; }
void micStop() {}
}
#endif
