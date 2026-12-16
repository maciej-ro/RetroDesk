// RetroDesk – battery voltage and the PCF85063 real-time clock
#include "../../config/board.h"
#if defined(ARDUINO) && !defined(RD_PMIC_AXP2101)
#include "power.h"
#include "../../config/board.h"
#include <Arduino.h>
#include <Wire.h>
#include <string.h>

namespace power {
static bool rtcOk = false;
static float vbat = 0;
static uint32_t lastRead = 0;
static float vHist[8];
static int nh = 0;

static uint8_t bcd2dec(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
static uint8_t dec2bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }

void begin() {
#if RD_BAT_PWR >= 0
  pinMode(RD_BAT_PWR, OUTPUT);
  digitalWrite(RD_BAT_PWR, HIGH);   // keep the power latch on when running from the battery
#endif
#if RD_BAT_ADC >= 0
  analogReadResolution(12);
  analogSetPinAttenuation(RD_BAT_ADC, ADC_11db);
#endif
#if RD_HAS_RTC_PCF85063
  Wire.beginTransmission(0x51);
  rtcOk = Wire.endTransmission() == 0;
#endif
}

float batteryVolts() {
#if RD_BAT_ADC >= 0
  if (millis() - lastRead > 2000 || !lastRead) {
    lastRead = millis();
    float v = analogReadMilliVolts(RD_BAT_ADC) / 1000.0f * RD_BAT_DIVIDER;
    vHist[nh++ % 8] = v;
    float s = 0;
    int n = nh < 8 ? nh : 8;
    for (int i = 0; i < n; i++) s += vHist[i];
    vbat = s / n;
  }
  return vbat;
#else
  return 0;
#endif
}

int batteryPct() {
  float v = batteryVolts();
  if (v < 2.5f) return -1;   // no battery (or USB only)
  // Simple Li-ion curve
  static const float V[] = {3.30f, 3.60f, 3.70f, 3.75f, 3.80f, 3.87f, 3.95f, 4.05f, 4.15f};
  static const int P[] = {0, 10, 25, 35, 50, 60, 75, 90, 100};
  if (v <= V[0]) return 0;
  for (int i = 1; i < 9; i++)
    if (v <= V[i]) return P[i - 1] + (int)((v - V[i - 1]) / (V[i] - V[i - 1]) * (P[i] - P[i - 1]));
  return 100;
}

bool charging() { return batteryVolts() > 4.18f; }
bool rtcPresent() { return rtcOk; }

bool rtcRead(struct tm &t) {
  if (!rtcOk) return false;
  Wire.beginTransmission(0x51);
  Wire.write(0x04);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(0x51, 7) != 7) return false;
  uint8_t r[7];
  for (int i = 0; i < 7; i++) r[i] = Wire.read();
  if (r[0] & 0x80) return false;   // oscillator stopped: time not valid
  memset(&t, 0, sizeof(t));
  t.tm_sec = bcd2dec(r[0] & 0x7F);
  t.tm_min = bcd2dec(r[1] & 0x7F);
  t.tm_hour = bcd2dec(r[2] & 0x3F);
  t.tm_mday = bcd2dec(r[3] & 0x3F);
  t.tm_wday = r[4] & 7;
  t.tm_mon = bcd2dec(r[5] & 0x1F) - 1;
  t.tm_year = bcd2dec(r[6]) + 100;
  return t.tm_year > 120;
}

void rtcWrite(const struct tm &t) {
  if (!rtcOk) return;
  Wire.beginTransmission(0x51);
  Wire.write(0x04);
  Wire.write(dec2bcd(t.tm_sec));
  Wire.write(dec2bcd(t.tm_min));
  Wire.write(dec2bcd(t.tm_hour));
  Wire.write(dec2bcd(t.tm_mday));
  Wire.write(t.tm_wday & 7);
  Wire.write(dec2bcd(t.tm_mon + 1));
  Wire.write(dec2bcd(t.tm_year % 100));
  Wire.endTransmission();
}
}  // namespace power
#endif
