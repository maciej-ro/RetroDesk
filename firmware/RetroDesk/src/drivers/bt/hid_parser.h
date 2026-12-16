// RetroDesk – minimal HID report descriptor parser: finds where buttons, X, Y and the wheel
// are inside a mouse input report. Works for BLE (HOGP) mice whose reports differ from the
// fixed "boot" format, e.g. 12- or 16-bit movement.
#pragma once
#include <stdint.h>
#include <stddef.h>

struct MouseLayout {
  bool valid = false;
  uint8_t reportId = 0;        // 0 = descriptor has no report ids
  uint16_t btnOff = 0;         // bit offsets inside the report (without the report id byte)
  uint8_t btnCount = 0;
  uint16_t xOff = 0, yOff = 0, wOff = 0;
  uint8_t xSize = 0, ySize = 0, wSize = 0;
  bool hasWheel = false;
};

// Parse a report map; returns true if a mouse input report was found.
bool hid_parse_mouse(const uint8_t *desc, size_t len, MouseLayout &out);
// Read a field from a report (little-endian bit order, as HID defines)
int32_t hid_bits(const uint8_t *data, size_t len, uint16_t bitOff, uint8_t bitSize, bool isSigned);
// Decode a report with a known layout. Returns false if the report is too short.
bool hid_decode_mouse(const MouseLayout &l, const uint8_t *data, size_t len, int &dx, int &dy, uint8_t &buttons, int &wheel);
