// RetroDesk – platform layer for the ESP32-S3 (Arduino core)
#ifdef ARDUINO
#include "platform.h"
#include "../../config/board.h"
#include "../../drivers/power/power.h"
#include "../../drivers/sd/sdcard.h"
#include "../../core/gfx/display.h"
#include "../../drivers/bt/ble_mouse.h"
#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <sys/time.h>
#include <stdarg.h>
#include <math.h>

namespace plat {

static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static Preferences prefs;
static bool prefsOpen = false;
int loadCore1 = -1;   // set by the main loop

static void openPrefs() {
  if (!prefsOpen) prefsOpen = prefs.begin("retrodesk", false);
}

uint32_t millis() { return ::millis(); }
void delayMs(uint32_t ms) { ::delay(ms); }
void *bigAlloc(size_t n) {
  void *p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return p ? p : malloc(n);
}
void bigFree(void *p) { free(p); }
size_t bigAllocMax() {
  size_t ps = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  size_t in = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  return ps > in ? ps : in;
}
void log(const char *fmt, ...) {
  char b[200];
  va_list a;
  va_start(a, fmt);
  vsnprintf(b, sizeof(b), fmt, a);
  va_end(a);
  Serial.println(b);
}
void lock() { portENTER_CRITICAL(&mux); }
void unlock() { portEXIT_CRITICAL(&mux); }

int32_t getInt(const char *k, int32_t def) {
  openPrefs();
  return prefs.getInt(k, def);
}
void setInt(const char *k, int32_t v) {
  openPrefs();
  prefs.putInt(k, v);
}
void getStr(const char *k, char *out, size_t n, const char *def) {
  openPrefs();
  String s = prefs.getString(k, def);
  strlcpy(out, s.c_str(), n);
}
void setStr(const char *k, const char *v) {
  openPrefs();
  prefs.putString(k, v);
}

bool localTime(struct tm *t) {
  time_t now = time(nullptr);
  if (now < 1700000000) return false;
  localtime_r(&now, t);
  return true;
}

void setTime(const struct tm &tIn) {
  struct tm t = tIn;
  time_t v = mktime(&t);   // local time -> epoch
  struct timeval tv = {v, 0};
  settimeofday(&tv, nullptr);
  struct tm u;
  gmtime_r(&v, &u);
  power::rtcWrite(u);      // the RTC keeps UTC
}

void sysInfo(SysInfo &s) {
  s.chip = ESP.getChipModel();
  s.cores = ESP.getChipCores();
  s.cpuMHz = getCpuFrequencyMhz();
  s.heapFree = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  s.heapTotal = heap_caps_get_total_size(MALLOC_CAP_INTERNAL);
  s.psramFree = ESP.getFreePsram();
  s.psramTotal = ESP.getPsramSize();
  s.flashSize = ESP.getFlashChipSize();
  s.tempC = temperatureRead();
  s.batteryPct = power::batteryPct();
  s.batteryV = power::batteryVolts();
  s.charging = power::charging();
  s.uptimeS = ::millis() / 1000;
  s.sdMounted = sdcard::mounted();
  s.sdTotal = sdcard::totalBytes();
  s.sdUsed = sdcard::usedBytes();
  s.cpuLoad[0] = -1;
  s.cpuLoad[1] = loadCore1;
}

int batteryPct() { return power::batteryPct(); }
void setBrightness(uint8_t pct) { display::setBrightness(pct); }
void restart() { ESP.restart(); }
void mouseForget() { blemouse::forget(); }
const char *boardName() { return RD_BOARD_NAME " " RD_BOARD_REV; }
const char *fsRoot() { return "/sd"; }
void saveTimeToRtc() {
  time_t now = time(nullptr);
  struct tm u;
  gmtime_r(&now, &u);
  power::rtcWrite(u);   // the RTC keeps UTC
}
const char *displayName() { return display::name(); }

struct TaskStart {
  void (*fn)(void *);
  void *arg;
};
static void taskTrampoline(void *p) {
  TaskStart ts = *(TaskStart *)p;
  delete (TaskStart *)p;
  ts.fn(ts.arg);   // everything fn created is gone when it returns
  vTaskDelete(nullptr);
}
bool startTask(void (*fn)(void *), void *arg, uint32_t stackBytes, int priority, const char *name) {
  TaskStart *ts = new TaskStart{fn, arg};
  if (xTaskCreate(taskTrampoline, name, stackBytes, ts, priority, nullptr) != pdPASS) {
    delete ts;
    return false;
  }
  return true;
}

}  // namespace plat
#endif
