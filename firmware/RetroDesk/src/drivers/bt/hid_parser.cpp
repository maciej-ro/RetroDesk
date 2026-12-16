// RetroDesk – HID report descriptor parser (mouse only)
#include "hid_parser.h"
#include <string.h>

int32_t hid_bits(const uint8_t *data, size_t len, uint16_t bitOff, uint8_t bitSize, bool isSigned) {
  uint32_t v = 0;
  for (int i = 0; i < bitSize; i++) {
    int b = bitOff + i;
    if ((size_t)(b >> 3) >= len) break;
    if (data[b >> 3] & (1 << (b & 7))) v |= (1u << i);
  }
  if (isSigned && bitSize < 32 && (v & (1u << (bitSize - 1)))) v |= ~((1u << bitSize) - 1);   // sign-extend
  return (int32_t)v;
}

bool hid_parse_mouse(const uint8_t *d, size_t len, MouseLayout &out) {
  uint16_t usagePage = 0;
  uint32_t reportSize = 0, reportCount = 0;
  uint8_t reportId = 0;
  uint32_t usages[16];
  int nUsages = 0;
  uint32_t usageMin = 0;
  bool haveRange = false;
  int depth = 0, mouseDepth = -1;   // collection depth of the Mouse application collection
  uint16_t bitPos[256];             // current bit offset per report id
  memset(bitPos, 0, sizeof(bitPos));
  MouseLayout cand;
  bool found = false;

  size_t i = 0;
  while (i < len) {
    uint8_t p = d[i++];
    if (p == 0xFE) {   // long item: skip
      if (i + 1 >= len) break;
      i += 2 + d[i];
      continue;
    }
    int size = p & 3;
    if (size == 3) size = 4;
    int type = (p >> 2) & 3, tag = p >> 4;
    uint32_t val = 0;
    for (int k = 0; k < size && i + k < len; k++) val |= (uint32_t)d[i + k] << (8 * k);
    i += size;

    if (type == 1) {   // global
      if (tag == 0x0) usagePage = val;
      else if (tag == 0x7) reportSize = val;
      else if (tag == 0x9) reportCount = val;
      else if (tag == 0x8) reportId = val;
    } else if (type == 2) {   // local
      uint32_t u = (size == 4) ? val : ((uint32_t)usagePage << 16) | val;
      if (tag == 0x0 && nUsages < 16) usages[nUsages++] = u;
      else if (tag == 0x1) { usageMin = u; haveRange = true; }
      else if (tag == 0x2) haveRange = true;   // usage maximum: fields are counted from usageMin
    } else if (type == 0) {   // main
      if (tag == 0xA) {   // Collection
        depth++;
        // Application collection (val 1) with usage Generic Desktop / Mouse
        if (val == 1 && nUsages > 0 && usages[0] == 0x00010002) mouseDepth = depth;
      } else if (tag == 0xC) {   // End Collection
        if (depth == mouseDepth) mouseDepth = -1;
        depth--;
      } else if (tag == 0x8) {   // Input
        bool constant = val & 1, variable = val & 2;
        uint16_t &pos = bitPos[reportId];
        if (mouseDepth >= 0 && !constant && variable) {
          for (uint32_t f = 0; f < reportCount; f++) {
            uint32_t u;
            if (haveRange) u = usageMin + f;
            else if (nUsages) u = usages[f < (uint32_t)nUsages ? f : nUsages - 1];
            else u = 0;
            uint16_t page = u >> 16, id = u & 0xFFFF;
            uint16_t off = pos + f * reportSize;
            if (page == 0x09) {   // buttons
              if (cand.btnCount == 0) cand.btnOff = off;
              if (cand.btnCount < 8) cand.btnCount++;
            } else if (page == 0x01 && id == 0x30) { cand.xOff = off; cand.xSize = reportSize; }
            else if (page == 0x01 && id == 0x31) { cand.yOff = off; cand.ySize = reportSize; }
            else if (page == 0x01 && id == 0x38) { cand.wOff = off; cand.wSize = reportSize; cand.hasWheel = true; }
          }
          if (cand.xSize && cand.ySize && !found) {
            cand.reportId = reportId;
            cand.valid = true;
            found = true;
          }
        }
        pos += reportSize * reportCount;
      }
      // Local items are reset after every main item
      nUsages = 0;
      haveRange = false;
    }
  }
  if (found) out = cand;
  return found;
}

bool hid_decode_mouse(const MouseLayout &l, const uint8_t *data, size_t len, int &dx, int &dy, uint8_t &buttons, int &wheel) {
  if (!l.valid) {
    // Boot protocol: buttons, x, y, [wheel]
    if (len < 3) return false;
    buttons = data[0] & 7;
    dx = (int8_t)data[1];
    dy = (int8_t)data[2];
    wheel = len > 3 ? (int8_t)data[3] : 0;
    return true;
  }
  size_t need = (l.yOff + l.ySize + 7) / 8;
  if (len < need) return false;
  uint8_t b = 0;
  for (int i = 0; i < l.btnCount && i < 3; i++)
    if (hid_bits(data, len, l.btnOff + i, 1, false)) b |= (1 << i);
  // HID order is left, right, middle – same as our MouseBtn bits
  buttons = b;
  dx = hid_bits(data, len, l.xOff, l.xSize, true);
  dy = hid_bits(data, len, l.yOff, l.ySize, true);
  wheel = (l.hasWheel && (size_t)((l.wOff + l.wSize + 7) / 8) <= len) ? hid_bits(data, len, l.wOff, l.wSize, true) : 0;
  return true;
}
