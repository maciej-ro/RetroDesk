// RetroDesk – Wi-Fi: scanning, connecting (the network is remembered), time from NTP.
#pragma once
#include <stdint.h>
#include <vector>
#include <string>

namespace net {
struct Ap {
  char ssid[33];
  int rssi;
  bool secure;
};
enum State : uint8_t { OFF, CONNECTING, CONNECTED, FAILED };

void begin();                                    // connects to the saved network, if any
void poll();                                     // call often from the main loop
bool startScan();
bool scanning();
const std::vector<Ap> &results();
void connect(const char *ssid, const char *pass);   // saved after a successful connection
void disconnect(bool forget);
State state();
const char *ssid();
const char *ip();
int rssi();
const char *savedSsid();                         // "" if none
bool timeSynced();

// Download a web page in the background (one at a time). Poll fetchDone(), then read the result.
struct FetchResult {
  int status = 0;            // HTTP status, or negative on connection errors
  std::string body;          // at most maxBytes
  std::string url;           // final address after redirects
  std::string contentType;
  bool truncated = false;
};
bool fetchStart(const char *url, size_t maxBytes);
bool fetchBusy();
bool fetchDone();            // true once, when a started download has finished
FetchResult &fetchResult();
}  // namespace net
