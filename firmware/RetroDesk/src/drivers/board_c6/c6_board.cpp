// RetroDesk – drivers for the Waveshare ESP32-C6-Touch-AMOLED-2.16:
//   display  CO5300 480x480 AMOLED over QSPI (esp_lcd + SH8601-compatible panel driver)
//   touch    CST9220 (I2C 0x5A)
//   power    AXP2101 PMIC (battery, display reset) + PCF85063 RTC
//   sdcard   TF slot in SPI mode on the display's SPI bus (shared SCK/MOSI/MISO, own CS)
#include "../../config/board.h"
#if defined(ARDUINO) && defined(RD_BOARD_C6_AMOLED_216)
#include <Arduino.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>
#include <driver/spi_master.h>
#include <driver/sdspi_host.h>
#include <esp_vfs_fat.h>
#include <sdmmc_cmd.h>
#include "esp_lcd_sh8601.h"
#include "i2c_bsp.h"
#include "axp2101_bsp.h"
#include "c6_board.h"
#include "../../core/gfx/display.h"
#include "../../core/input/input.h"
#include "../touch/touch.h"
#include "../power/power.h"
#include "../sd/sdcard.h"

namespace c6 {
static I2cMasterBus *i2c = nullptr;
I2cMasterBus &bus() {
  if (!i2c) i2c = new I2cMasterBus(RD_I2C_SCL, RD_I2C_SDA, I2C_NUM_0);
  return *i2c;
}
}  // namespace c6

// ==========================================================================================
namespace display {
static esp_lcd_panel_handle_t panel = nullptr;
static esp_lcd_panel_io_handle_t io = nullptr;
static SemaphoreHandle_t done = nullptr;
static SemaphoreHandle_t busMtx = nullptr;   // display <-> SD card (same SPI bus)
static volatile bool busy = false;

static const sh8601_lcd_init_cmd_t INIT[] = {
    {0x11, (uint8_t[]){0x00}, 0, 600},
    {0xFE, (uint8_t[]){0x20}, 1, 0},
    {0x19, (uint8_t[]){0x10}, 1, 0},
    {0x1C, (uint8_t[]){0xA0}, 1, 0},
    {0xFE, (uint8_t[]){0x00}, 1, 0},
    {0xC4, (uint8_t[]){0x80}, 1, 0},
    {0x3A, (uint8_t[]){0x55}, 1, 0},
    {0x35, (uint8_t[]){0x00}, 1, 0},
    {0x36, (uint8_t[]){0x30}, 1, 0},
    {0x53, (uint8_t[]){0x20}, 1, 0},
    {0x51, (uint8_t[]){0xFF}, 1, 0},
    {0x63, (uint8_t[]){0xFF}, 1, 0},
    {0x2A, (uint8_t[]){0x00, 0x00, 0x01, 0xDF}, 4, 0},
    {0x2B, (uint8_t[]){0x00, 0x00, 0x01, 0xDF}, 4, 0},
    {0x29, (uint8_t[]){0x00}, 0, 100},
};

static bool onDone(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *) {
  BaseType_t woken = pdFALSE;
  busy = false;
  xSemaphoreGiveFromISR(done, &woken);
  return woken == pdTRUE;
}

bool begin() {
  done = xSemaphoreCreateBinary();
  busMtx = xSemaphoreCreateRecursiveMutex();
  spi_bus_config_t bc = {};
  bc.sclk_io_num = RD_QSPI_SCK;
  bc.data0_io_num = RD_QSPI_D0;
  bc.data1_io_num = RD_QSPI_D1;
  bc.data2_io_num = RD_QSPI_D2;
  bc.data3_io_num = RD_QSPI_D3;
  bc.max_transfer_sz = RD_PANEL_W * 24 * 2 + 64;
  if (spi_bus_initialize(SPI2_HOST, &bc, SPI_DMA_CH_AUTO) != ESP_OK) return false;
  esp_lcd_panel_io_spi_config_t ioc = {};
  ioc.cs_gpio_num = RD_QSPI_CS;
  ioc.dc_gpio_num = -1;
  ioc.spi_mode = 0;
  ioc.pclk_hz = 40 * 1000 * 1000;
  ioc.trans_queue_depth = 2;
  ioc.on_color_trans_done = onDone;
  ioc.lcd_cmd_bits = 32;
  ioc.lcd_param_bits = 8;
  ioc.flags.quad_mode = true;
  if (esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &ioc, &io) != ESP_OK) return false;
  sh8601_vendor_config_t vc = {};
  vc.init_cmds = INIT;
  vc.init_cmds_size = sizeof(INIT) / sizeof(INIT[0]);
  vc.flags.use_qspi_interface = 1;
  esp_lcd_panel_dev_config_t pc = {};
  pc.reset_gpio_num = -1;
  pc.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
  pc.bits_per_pixel = 16;
  pc.vendor_config = &vc;
  if (esp_lcd_new_panel_sh8601(io, &pc, &panel) != ESP_OK) return false;
  // The panel reset line is powered from the PMIC (ALDO3)
  Axp2101_SetAldo3(1);
  delay(100);
  Axp2101_SetAldo3(0);
  delay(100);
  Axp2101_SetAldo3(1);
  delay(100);
  return esp_lcd_panel_init(panel) == ESP_OK;
}

int width() { return RD_PANEL_W; }
int height() { return RD_PANEL_H; }
const char *name() { return "CO5300 AMOLED (QSPI)"; }

// Several tasks may wait here (the desktop and an SD card user), so they watch the flag and
// use the semaphore only as a wake-up.
void sync() {
  uint32_t t0 = millis();
  while (busy && millis() - t0 < 200) xSemaphoreTake(done, 1);
  busy = false;
}

void lockBus() {
  if (busMtx) xSemaphoreTakeRecursive(busMtx, portMAX_DELAY);
  sync();
}
void unlockBus() {
  if (busMtx) xSemaphoreGiveRecursive(busMtx);
}

void push(int x, int y, int w, int h, uint16_t *px) {
  // The panel expects big-endian RGB565: swap bytes while the previous strip is still sending
  int n = w * h;
  for (int i = 0; i < n; i++) px[i] = (px[i] >> 8) | (px[i] << 8);
  // The bus lock is held only to start the transfer (it then runs on while the next strip is
  // drawn), so an SD card user in another task gets the bus between two strips.
  lockBus();
  busy = true;
  esp_lcd_panel_draw_bitmap(panel, x, y, x + w, y + h, px);
  unlockBus();
}

void setBrightness(uint8_t pct) {
  if (pct > 100) pct = 100;
  uint8_t v = 10 + pct * 245 / 100;
  lockBus();
  esp_lcd_panel_io_tx_param(io, (0x02 << 24) | (0x51 << 8), &v, 1);
  unlockBus();
}
}  // namespace display

// ==========================================================================================
namespace touch {
static i2c_master_dev_handle_t dev = nullptr;
static bool ok = false, wasDown = false;
static uint32_t lastPoll = 0;

bool begin() {
  pinMode(RD_TOUCH_RST, OUTPUT);
  digitalWrite(RD_TOUCH_RST, LOW);
  delay(20);
  digitalWrite(RD_TOUCH_RST, HIGH);
  delay(150);
  if (i2c_master_probe(c6::bus().Get_I2cBusHandle(), RD_TOUCH_ADDR, 50) != ESP_OK) return false;
  i2c_device_config_t cfg = {};
  cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  cfg.scl_speed_hz = 400000;
  cfg.device_address = RD_TOUCH_ADDR;
  ok = i2c_master_bus_add_device(c6::bus().Get_I2cBusHandle(), &cfg, &dev) == ESP_OK;
  return ok;
}
bool present() { return ok; }

void poll() {
  if (!ok || millis() - lastPoll < 15) return;
  lastPoll = millis();
  uint8_t reg[2] = {0xD0, 0x00}, d[10] = {0};
  c6::bus().i2c_master_write_read_dev(dev, reg, 2, d, 10);
  bool down = d[6] == 0xAB && (d[5] & 0x7F) > 0 && (d[0] & 0x0F) == 0x06;
  int x = 0, y = 0;
  if (down) {   // same mapping as DeskPilot / SpotiPilot on this board
    y = ((int)d[1] << 4) | (d[3] >> 4);
    int rx = ((int)d[2] << 4) | (d[3] & 0x0F);
    x = rx < RD_PANEL_W ? RD_PANEL_W - 1 - rx : 0;
    if (y >= RD_PANEL_H) y = RD_PANEL_H - 1;
  }
  static int lx = 0, ly = 0;
  if (down) { lx = x; ly = y; }
  if (down || wasDown) input::touchReport(down, lx, ly);
  wasDown = down;
}
}  // namespace touch

// ==========================================================================================
namespace power {
static i2c_master_dev_handle_t rtc = nullptr;
static uint8_t bcd2dec(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
static uint8_t dec2bcd(int v) { return ((v / 10) << 4) | (v % 10); }

void begin() {
  Custom_PmicPortInit(&c6::bus(), 0x34);
  if (i2c_master_probe(c6::bus().Get_I2cBusHandle(), 0x51, 50) == ESP_OK) {
    i2c_device_config_t cfg = {};
    cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    cfg.device_address = 0x51;
    cfg.scl_speed_hz = 300000;
    if (i2c_master_bus_add_device(c6::bus().Get_I2cBusHandle(), &cfg, &rtc) != ESP_OK) rtc = nullptr;
  }
}
float batteryVolts() { return Axp2101_BattVoltage() / 1000.0f; }
int batteryPct() {
  static int cached = -1;
  static uint32_t t = 0;
  if (!t || millis() - t > 5000) {   // the PMIC is on I2C: do not read it every frame
    t = millis();
    cached = Axp2101_BatteryPercent();
  }
  return cached;
}
bool charging() { return Axp2101_IsCharging(); }
bool rtcPresent() { return rtc != nullptr; }

bool rtcRead(struct tm &t) {
  if (!rtc) return false;
  uint8_t r[7];
  if (c6::bus().i2c_read_buff(rtc, 0x04, r, 7) != ESP_OK) return false;
  if (r[0] & 0x80) return false;   // oscillator was stopped: time not valid
  memset(&t, 0, sizeof(t));
  t.tm_sec = bcd2dec(r[0] & 0x7F);
  t.tm_min = bcd2dec(r[1] & 0x7F);
  t.tm_hour = bcd2dec(r[2] & 0x3F);
  t.tm_mday = bcd2dec(r[3] & 0x3F);
  t.tm_wday = r[4] & 7;
  t.tm_mon = bcd2dec(r[5] & 0x1F) - 1;
  t.tm_year = bcd2dec(r[6]) + 100;
  return t.tm_year > 120 && t.tm_mon >= 0 && t.tm_mon < 12;
}

void rtcWrite(const struct tm &t) {
  if (!rtc) return;
  uint8_t b[7] = {dec2bcd(t.tm_sec), dec2bcd(t.tm_min), dec2bcd(t.tm_hour), dec2bcd(t.tm_mday), (uint8_t)(t.tm_wday & 7), dec2bcd(t.tm_mon + 1), dec2bcd(t.tm_year % 100)};
  c6::bus().i2c_write_buff(rtc, 0x04, b, 7);
}
}  // namespace power

// ==========================================================================================
namespace sdcard {
static sdmmc_card_t *card = nullptr;

bool begin() {
  // The SPI bus already exists (display). The card is another device on it with its own CS.
  sdmmc_host_t host = SDSPI_HOST_DEFAULT();
  host.slot = SPI2_HOST;
  host.max_freq_khz = 20000;
  sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
  slot.gpio_cs = (gpio_num_t)RD_SD_CS;
  slot.host_id = SPI2_HOST;
  esp_vfs_fat_sdmmc_mount_config_t mc = {};
  mc.format_if_mount_failed = false;
  mc.max_files = 5;
  mc.allocation_unit_size = 16 * 1024;
  display::sync();
  return esp_vfs_fat_sdspi_mount("/sd", &host, &slot, &mc, &card) == ESP_OK;
}
bool mounted() { return card != nullptr; }
uint64_t totalBytes() { return card ? (uint64_t)card->csd.capacity * card->csd.sector_size : 0; }
uint64_t usedBytes() {
  uint64_t total = 0, freeB = 0;
  if (!card || esp_vfs_fat_info("/sd", &total, &freeB) != ESP_OK) return 0;
  return total - freeB;
}
const char *typeName() {
  if (!card) return "none";
  return (card->ocr & (1 << 30)) ? "SDHC" : "SD";
}
}  // namespace sdcard
#endif
