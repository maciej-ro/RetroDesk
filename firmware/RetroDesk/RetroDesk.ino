// RetroDesk – a small retro desktop for ESP32 boards with an AMOLED screen
// Boards (src/config/board.h):
//   * Waveshare ESP32-C6-Touch-AMOLED-2.16 (default for ESP32-C6 builds)
//     Arduino IDE: board "ESP32C6 Dev Module", Flash 16MB, Partition "Huge APP (3MB No OTA/1MB SPIFFS)",
//     USB CDC On Boot "Enabled".
//   * Waveshare ESP32-S3-Touch-AMOLED-2.41 (default for ESP32-S3 builds)
//     Arduino IDE: board "ESP32S3 Dev Module", PSRAM "OPI PSRAM", Flash 16MB,
//     Partition "16M Flash (3MB APP/9.9MB FATFS)", USB CDC On Boot "Enabled".
//
// Tasks: the desktop (window manager + apps) runs in loop(); the Bluetooth mouse task and the
// NimBLE host run in their own tasks (on core 0 of the S3; the C6 has a single core).
#include <Arduino.h>
#include <esp_system.h>
#include <Wire.h>
#include "src/config/board.h"
#include "src/config/version.h"
#include "src/core/audio/sound.h"
#include "src/core/system/motion.h"
#include "src/core/gfx/display.h"
#include "src/core/gfx/screen.h"
#include "src/core/input/input.h"
#include "src/core/window/wm.h"
#include "src/core/system/boot.h"
#include "src/core/system/platform.h"
#include "src/core/system/desktop_main.h"
#include "src/core/system/net.h"
#include "src/drivers/power/expander.h"
#include "src/drivers/power/power.h"
#include "src/drivers/touch/touch.h"
#include "src/drivers/sd/sdcard.h"
#include "src/drivers/bt/ble_mouse.h"
#if defined(RD_BOARD_C6_AMOLED_216)
#include "src/drivers/board_c6/c6_board.h"
#endif
#include <sys/time.h>

namespace plat { extern int loadCore1; }
void startup_run();

void setup() {
  Serial.begin(115200);
#if defined(RD_BOARD_C6_AMOLED_216)
  c6::bus();          // I2C bus (ESP-IDF driver) shared by PMIC, touch and RTC
  power::begin();     // the PMIC powers the display: first
#else
  Wire.begin(RD_I2C_SDA, RD_I2C_SCL, 400000);
  power::begin();
  expander::begin(RD_EXPANDER_ADDR);
#endif

  // Display first, so the boot screen can show the rest
  bool dispOk = display::begin();
  bool scrOk = screen::begin(display::width(), display::height(), RD_FRAMEBUFFER);
  if (!dispOk || !scrOk) {
    Serial.printf("RetroDesk: display %d, screen buffers %d – cannot continue\n", dispOk, scrOk);
    for (;;) delay(1000);
  }
  boot::begin();
  char b[48];
  if (screen::hasFrameBuffer()) {
    snprintf(b, sizeof(b), "%d KB, frame buffer", (int)(ESP.getPsramSize() / 1024));
    boot::step("PSRAM", true, b);
  } else {
    snprintf(b, sizeof(b), "%d KB free", (int)(ESP.getFreeHeap() / 1024));   // no PSRAM: strip rendering
    boot::step("RAM", true, b);
  }
  snprintf(b, sizeof(b), "%dx%d", display::width(), display::height());
  boot::step("Display", true, b);
  {
    // Tell the user when the last restart was a crash, not a normal power-on or reset button
    esp_reset_reason_t rr = esp_reset_reason();
    const char *why = rr == ESP_RST_PANIC ? "crash (panic)" : rr == ESP_RST_INT_WDT || rr == ESP_RST_TASK_WDT || rr == ESP_RST_WDT ? "crash (watchdog)"
                    : rr == ESP_RST_BROWNOUT ? "power dip (brownout)" : nullptr;
    if (why) {
      boot::step("Last reset", false, why);
      Serial.printf("[boot] last reset: %s\n", why);
    }
  }
  boot::progress(20);

  // Clock: RTC (UTC) -> system time, Polish time zone by default
  char tz[48];
  plat::getStr("tz", tz, sizeof(tz), "CET-1CEST,M3.5.0,M10.5.0/3");
  setenv("TZ", tz, 1);
  tzset();
  struct tm t;
  bool rtc = power::rtcRead(t);
  if (rtc) {
    setenv("TZ", "UTC0", 1);
    tzset();
    time_t v = mktime(&t);
    setenv("TZ", tz, 1);
    tzset();
    struct timeval tv = {v, 0};
    settimeofday(&tv, nullptr);
  }
  boot::step("Clock", rtc, rtc ? "RTC" : "not set");
  boot::progress(35);

  boot::step("Settings", true, "NVS");
  desktop::applySavedSettings();
  boot::progress(45);

  bool tOk = touch::begin();
#if defined(RD_TOUCH_CST9220)
  boot::step("Touch", tOk, tOk ? "CST9220" : "not found");
#else
  boot::step("Touch", tOk, tOk ? "FT6336" : "not found");
#endif
  bool sdOk = sdcard::begin();
  if (sdOk) snprintf(b, sizeof(b), "%s, %d MB", sdcard::typeName(), (int)(sdcard::totalBytes() / 1048576));
  boot::step("SD card", sdOk, sdOk ? b : "no card");
  boot::progress(65);

  int bat = power::batteryPct();
  if (bat >= 0) snprintf(b, sizeof(b), "%d%% (%.2f V)", bat, power::batteryVolts());
  boot::step("Battery", true, bat >= 0 ? b : "USB power");

  input::begin(display::width(), display::height());
  bool btOk = blemouse::begin();
  snd::begin();   // ES8311 speaker (C6 board); needs the I2C bus
  boot::step("Sound", snd::available(), snd::available() ? (snd::micAvailable() ? "speaker + microphone" : "ES8311 speaker") : "no speaker");
  if (motion::begin()) boot::step("Motion", true, motion::calibrated() ? "QMI8658" : "QMI8658, not calibrated");
  boot::step("Bluetooth", btOk, "looking for a mouse");
  net::begin();   // connects in the background to the saved network
  boot::step("Wi-Fi", true, net::savedSsid()[0] ? net::savedSsid() : "off (Start > System > Wi-Fi)");
  boot::progress(85);

  wm::begin(RD_CORNER_INSET, RD_DRAG_OUTLINE);
  boot::step("Desktop", true, "RetroDesk " RD_VERSION);
  boot::finish();
  desktop::applySavedSettings();   // also arms the screen saver (needs the window manager)
  snd::play(snd::S_STARTUP);
  startup_run();                    // apps chosen in "Startup"
}

void loop() {
  uint32_t t0 = micros();
  touch::poll();
  desktop::loopOnce();
  // Rough load of the desktop core: busy time vs. the 16 ms frame budget
  static uint32_t busy = 0, frames = 0;
  busy += micros() - t0;
  if (++frames == 60) {
    plat::loadCore1 = busy / (60 * 160);   // % of 16 ms
    if (plat::loadCore1 > 100) plat::loadCore1 = 100;
    busy = frames = 0;
  }
  uint32_t used = (micros() - t0) / 1000;
  delay(used < 15 ? 16 - used : 1);   // about 60 frames per second
}
