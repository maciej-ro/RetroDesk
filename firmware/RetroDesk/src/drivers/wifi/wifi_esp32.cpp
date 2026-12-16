// RetroDesk – Wi-Fi on the ESP32 (Arduino WiFi library) + NTP time
#ifdef ARDUINO
#include "../../core/system/net.h"
#include "../../core/system/platform.h"
#include <Arduino.h>
#include <WiFi.h>
#include <esp_sntp.h>
#include <HTTPClient.h>
#include <esp_heap_caps.h>
#include "../../config/version.h"
#include <WiFiClientSecure.h>
#include <algorithm>

namespace net {

static std::vector<Ap> aps;
static bool scanRunning = false;
static volatile State st = OFF;
static char curSsid[33] = "", pending[33] = "", pendingPass[65] = "", saved[33] = "", ipStr[16] = "";
static uint32_t connectStart = 0;
static bool synced = false, savePending = false;

static void onEvent(WiFiEvent_t ev) {
  if (ev == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
    st = CONNECTED;
    snprintf(ipStr, sizeof(ipStr), "%s", WiFi.localIP().toString().c_str());
  } else if (ev == ARDUINO_EVENT_WIFI_STA_DISCONNECTED || ev == ARDUINO_EVENT_WIFI_STA_LOST_IP) {
    if (st == CONNECTED) st = CONNECTING;   // auto-reconnect is on
    ipStr[0] = 0;
  }
}

static void startNtp() {
  char tz[48];
  plat::getStr("tz", tz, sizeof(tz), "CET-1CEST,M3.5.0,M10.5.0/3");
  configTzTime(tz, "pool.ntp.org", "time.google.com");
}

void begin() {
  plat::getStr("wssid", saved, sizeof(saved), "");
  WiFi.onEvent(onEvent);
  if (!saved[0]) return;   // Wi-Fi stays off until the user picks a network
  char pass[65];
  plat::getStr("wpass", pass, sizeof(pass), "");
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(saved, pass);
  snprintf(curSsid, sizeof(curSsid), "%s", saved);
  st = CONNECTING;
  connectStart = millis();
}

void poll() {
  if (scanRunning) {
    int n = WiFi.scanComplete();
    if (n >= 0 || n == WIFI_SCAN_FAILED) {
      aps.clear();
      for (int i = 0; i < n; i++) {
        String s = WiFi.SSID(i);
        if (!s.length()) continue;
        bool dup = false;
        for (Ap &a : aps)
          if (!strcmp(a.ssid, s.c_str())) {
            dup = true;
            if (WiFi.RSSI(i) > a.rssi) a.rssi = WiFi.RSSI(i);
          }
        if (dup) continue;
        Ap a;
        snprintf(a.ssid, sizeof(a.ssid), "%s", s.c_str());
        a.rssi = WiFi.RSSI(i);
        a.secure = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
        aps.push_back(a);
      }
      std::sort(aps.begin(), aps.end(), [](const Ap &a, const Ap &b) { return a.rssi > b.rssi; });
      WiFi.scanDelete();
      scanRunning = false;
    }
  }
  if (st == CONNECTED) {
    if (savePending) {   // remember the network only after it worked
      plat::setStr("wssid", pending);
      plat::setStr("wpass", pendingPass);
      snprintf(saved, sizeof(saved), "%s", pending);
      savePending = false;
    }
    static bool ntpStarted = false;
    if (!ntpStarted) {
      startNtp();
      ntpStarted = true;
    }
    if (!synced && sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
      synced = true;
      plat::saveTimeToRtc();
    }
  } else if (st == CONNECTING && savePending && millis() - connectStart > 15000) {
    st = FAILED;   // a new network that did not work: stop trying
    savePending = false;
    WiFi.disconnect(true);
  }
}

bool startScan() {
  if (scanRunning) return true;
  if (WiFi.getMode() == WIFI_OFF) WiFi.mode(WIFI_STA);
  scanRunning = WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING;
  return scanRunning;
}
bool scanning() { return scanRunning; }
const std::vector<Ap> &results() { return aps; }

void connect(const char *ssid, const char *pass) {
  snprintf(pending, sizeof(pending), "%s", ssid);
  snprintf(pendingPass, sizeof(pendingPass), "%s", pass ? pass : "");
  snprintf(curSsid, sizeof(curSsid), "%s", ssid);
  savePending = true;
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  WiFi.setAutoReconnect(true);
  WiFi.begin(pending, pendingPass);
  st = CONNECTING;
  connectStart = millis();
}

void disconnect(bool forget) {
  WiFi.disconnect(true);
  st = OFF;
  ipStr[0] = 0;
  if (forget) {
    plat::setStr("wssid", "");
    plat::setStr("wpass", "");
    saved[0] = 0;
    curSsid[0] = 0;
  }
}

State state() { return st; }
const char *ssid() { return curSsid; }
const char *ip() { return ipStr; }
int rssi() { return st == CONNECTED ? WiFi.RSSI() : -127; }
const char *savedSsid() { return saved; }
bool timeSynced() { return synced; }

// ---- background download ---------------------------------------------------------------------
static FetchResult fres;
static volatile bool fBusy = false, fFinished = false;
static std::string fUrl;
static size_t fMax = 32768;

static std::string absUrl(const std::string &base, const std::string &loc) {
  if (loc.find("://") != std::string::npos) return loc;
  size_t se = base.find("://");
  std::string scheme = se == std::string::npos ? "http" : base.substr(0, se);
  if (loc.compare(0, 2, "//") == 0) return scheme + ":" + loc;
  size_t hostEnd = base.find('/', se == std::string::npos ? 0 : se + 3);
  std::string origin = hostEnd == std::string::npos ? base : base.substr(0, hostEnd);
  if (!loc.empty() && loc[0] == '/') return origin + loc;
  size_t lastSlash = base.rfind('/');
  return (lastSlash != std::string::npos && lastSlash > se + 2 ? base.substr(0, lastSlash + 1) : origin + "/") + loc;
}

// Runs inside the download task. Everything lives in this function's scope, so all destructors
// (TLS client, strings) have run before the task deletes itself – otherwise memory leaks on every page.
static void fetchRun() {
  FetchResult r;
  std::string url = fUrl;
  Serial.printf("[web] GET %s  heap %u, largest %u\n", url.c_str(), (unsigned)ESP.getFreeHeap(), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
  for (int hop = 0; hop < 6; hop++) {
    bool https = url.compare(0, 8, "https://") == 0;
    WiFiClientSecure *tls = nullptr;
    WiFiClient *plain = nullptr;
    WiFiClient *cli;
    if (https) {
      tls = new WiFiClientSecure();
      tls->setInsecure();   // no certificate store on the device: pages are only displayed
      cli = tls;
    } else
      cli = plain = new WiFiClient();
    HTTPClient http;
    http.setTimeout(12000);
    http.setConnectTimeout(8000);
    http.useHTTP10(true);   // HTTP/1.0: no chunked transfer encoding, the body arrives as plain bytes
    http.setReuse(false);
    http.setUserAgent("Mozilla/5.0 (compatible; RetroDesk/" RD_VERSION "; text browser)");
    http.addHeader("Accept", "text/html,text/plain;q=0.9,*/*;q=0.1");
    const char *hdrs[] = {"Location", "Content-Type"};
    http.collectHeaders(hdrs, 2);
    int code = -1;
    if (http.begin(*cli, url.c_str())) code = http.GET();
    r.status = code;
    r.url = url;
    bool redirect = code >= 300 && code < 400 && http.hasHeader("Location");
    if (redirect) url = absUrl(url, http.header("Location").c_str());
    else {
      r.contentType = http.header("Content-Type").c_str();
      bool texty = r.contentType.empty() || r.contentType.find("text") != std::string::npos || r.contentType.find("html") != std::string::npos ||
                   r.contentType.find("xml") != std::string::npos;
      if (code > 0 && texty) {
        // Never take more than a third of the largest free block: the page is parsed into a second copy.
        size_t cap = fMax, room = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 3;
        if (cap > room) cap = room;
        int len = http.getSize();
        if (len > 0 && (size_t)len < cap) cap = len;
        r.body.reserve(cap);
        WiFiClient *st = http.getStreamPtr();
        char buf[512];
        uint32_t t0 = millis(), lastData = millis();
        while ((http.connected() || st->available()) && millis() - t0 < 20000 && millis() - lastData < 8000) {
          size_t av = st->available();
          if (!av) {
            delay(10);
            continue;
          }
          int n = st->read((uint8_t *)buf, av > sizeof(buf) ? sizeof(buf) : av);
          if (n <= 0) continue;
          lastData = millis();
          if (r.body.size() + n >= cap) {
            r.body.append(buf, cap - r.body.size());
            r.truncated = len < 0 || (size_t)len > cap;
            break;
          }
          r.body.append(buf, n);
          if (len > 0 && (int)r.body.size() >= len) break;
        }
      }
    }
    http.end();
    cli->stop();
    delete tls;
    delete plain;
    if (!redirect) break;
  }
  Serial.printf("[web] %d, %u bytes%s, heap %u\n", r.status, (unsigned)r.body.size(), r.truncated ? " (cut)" : "", (unsigned)ESP.getFreeHeap());
  fres = std::move(r);
}

static void fetchTask(void *) {
  fetchRun();
  fBusy = false;
  fFinished = true;
  vTaskDelete(nullptr);
}

bool fetchStart(const char *url, size_t maxBytes) {
  if (fBusy || st != CONNECTED) return false;
  fUrl = url;
  fMax = maxBytes;
  fBusy = true;
  fFinished = false;
  fres = FetchResult();   // free the previous page before downloading the next one
  // TLS handshakes need a deep stack; 10 KB overflowed and reset the board.
  if (heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < 60000 || xTaskCreate(fetchTask, "fetch", 20480, nullptr, 1, nullptr) != pdPASS) {
    fBusy = false;
    return false;
  }
  return true;
}
bool fetchBusy() { return fBusy; }
bool fetchDone() {
  if (!fFinished) return false;
  fFinished = false;
  return true;
}
FetchResult &fetchResult() { return fres; }

}  // namespace net
#endif
