// RetroDesk – web panel: a small web server on the device for the computer's browser.
// Files on the SD card (list, upload, download, new folder, rename, delete) and firmware updates.
// It runs only while the Wi-Fi Transfer app has it on; every request needs the 6-digit code that
// the device shows (a new one each time the server starts), so others on the network cannot use it.
#pragma once
#include <stdint.h>

namespace webpanel {
bool start();          // false without Wi-Fi
void stop();
bool running();
const char *code();
const char *address(); // "http://192.168.1.23/"

struct Stats {
  uint32_t requests;
  char last[96];        // last thing that happened ("Uploaded Music/song.mp3")
  char transfer[64];    // file being uploaded / downloaded now ("" if none)
  uint32_t done, total; // bytes of that transfer (total 0 = unknown)
  bool firmware;        // the transfer is a firmware update
  bool restarting;      // the update finished: the device restarts in a moment
};
void stats(Stats &out);
}  // namespace webpanel
