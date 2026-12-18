// RetroDesk – updates over Wi-Fi from the project's website (GitHub Pages): firmware/version.json
// says what the newest version is, firmware/RetroDesk.bin (or the S3 one) is the program.
// The new program is written into the second app partition and checked before the device
// switches to it, so a broken download cannot brick the board.
#pragma once
#include <stdint.h>

namespace updater {
enum State : uint8_t { IDLE, CHECKING, AVAILABLE, LATEST, INSTALLING, DONE, FAILED };
bool canUpdate();          // the partition table has room for a second program
void check();              // background
void install();            // background; restarts the device when done
State state();
const char *latest();      // version on the website
const char *notes();       // what is new (one line)
int progress();            // 0..100 while installing
const char *error();
const char *partitionNote(); // which program slot runs now ("app0")
bool newer(const char *a, const char *b);   // version a > b ("0.7.10" > "0.7.9")
}  // namespace updater
