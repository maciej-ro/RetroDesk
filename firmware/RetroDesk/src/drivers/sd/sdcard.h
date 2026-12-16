// RetroDesk – TF / SD card (SPI). Mounted at "/sd".
#pragma once
#include <stdint.h>
namespace sdcard {
bool begin();
bool mounted();
uint64_t totalBytes();
uint64_t usedBytes();
const char *typeName();
}
