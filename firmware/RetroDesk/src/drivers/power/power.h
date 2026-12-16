// RetroDesk – battery, RTC (PCF85063) and power helpers
#pragma once
#include <stdint.h>
#include <time.h>
namespace power {
void begin();
float batteryVolts();   // 0 if not available
int batteryPct();       // -1 if no battery detected
bool charging();
bool rtcPresent();
bool rtcRead(struct tm &t);
void rtcWrite(const struct tm &t);
}
