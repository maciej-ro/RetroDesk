// RetroDesk – Bluetooth LE mouse
#pragma once
#include <stdint.h>
namespace blemouse {
bool begin();          // start the Bluetooth task (core 0)
void forget();         // remove pairing, look for a new mouse
bool isConnected();
const char *name();
uint32_t reportCount();
}
