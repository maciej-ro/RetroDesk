// RetroDesk – the board as a Bluetooth LE keyboard for a computer or phone (StreamPad).
// Keyboard keys with modifiers and media keys (play/pause, volume …). The computer pairs with
// "RetroDesk" in its Bluetooth settings; after that it reconnects by itself.
#pragma once
#include <stdint.h>

namespace blekbd {
// modifier bits
enum : uint8_t { CTRL = 1, SHIFT = 2, ALT = 4, GUI = 8 };   // GUI = Windows / Command key
// Registers the keyboard service. Must run at start-up, right after the Bluetooth stack starts
// and before any connection or scan (NimBLE can only add GATT services while nothing is going on).
void prepare();
bool begin();                 // advertise the keyboard (once; it stays on)
bool started();
bool connected();
void key(uint8_t mods, uint8_t usage);   // press and release (usage: HID keyboard page)
void media(uint16_t usage);              // press and release (HID consumer page)
uint32_t sent();
}  // namespace blekbd
