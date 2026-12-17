// RetroDesk – platform layer. The core and the apps only talk to the hardware through
// these functions, so the same code also runs in the desktop simulator (sim/).
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <time.h>

namespace plat {
uint32_t millis();
void delayMs(uint32_t ms);
void *bigAlloc(size_t n);   // large buffers: PSRAM on the ESP32
void bigFree(void *p);
size_t bigAllocMax();       // largest block bigAlloc() can give right now
void log(const char *fmt, ...);

// Short critical section (used by the input queue, which is filled from the Bluetooth task)
void lock();
void unlock();

// Persistent settings (NVS "retrodesk")
int32_t getInt(const char *key, int32_t def);
void setInt(const char *key, int32_t v);
void getStr(const char *key, char *out, size_t n, const char *def);
void setStr(const char *key, const char *v);

// Time: false if the clock is not set yet
bool localTime(struct tm *t);
void setTime(const struct tm &t);

// System information
struct SysInfo {
  const char *chip;
  int cores, cpuMHz;
  uint32_t heapFree, heapTotal, psramFree, psramTotal, flashSize;
  float tempC;          // chip temperature (NAN if unknown)
  int batteryPct;       // -1 if no battery
  float batteryV;
  bool charging;
  uint32_t uptimeS;
  bool sdMounted;
  uint64_t sdTotal, sdUsed;
  int cpuLoad[2];       // % per core (approximate, -1 if unknown)
};
void sysInfo(SysInfo &s);
int batteryPct();       // cached, cheap
void setBrightness(uint8_t pct);
void restart();
void mouseForget();     // remove the Bluetooth pairing
const char *boardName();
const char *fsRoot();   // where the SD card is mounted ("/sd" on the board)
void saveTimeToRtc();   // after NTP: store the system time in the RTC
const char *displayName();
// Run fn(arg) in a background task (the task ends when fn returns). Returns false when no task
// could be started – in the simulator always, the caller then runs the work itself.
bool startTask(void (*fn)(void *), void *arg, uint32_t stackBytes, int priority, const char *name);
}  // namespace plat
