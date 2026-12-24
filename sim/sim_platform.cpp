// RetroDesk simulator – platform + display stubs for running the desktop on a PC.
// The "display" is an in-memory image that can be saved as PPM screenshots.
#include "../firmware/RetroDesk/src/core/system/platform.h"
#include "../firmware/RetroDesk/src/core/gfx/display.h"
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <vector>

int SIM_W = 600, SIM_H = 450;
extern bool simC6;
std::vector<uint16_t> simPanel;
uint32_t simClock = 0;   // simulated millis (advanced by the scenario)

namespace display {
bool begin() {
  simPanel.assign(SIM_W * SIM_H, 0);
  return true;
}
int width() { return SIM_W; }
int height() { return SIM_H; }
const char *name() { return "Simulator (PC)"; }
void push(int x, int y, int w, int h, uint16_t *px) {
  for (int j = 0; j < h; j++) memcpy(&simPanel[(y + j) * SIM_W + x], px + j * w, w * 2);
}
void setBrightness(uint8_t) {}
void sync() {}
void lockBus() {}
void unlockBus() {}
}  // namespace display

#include "../firmware/RetroDesk/src/core/audio/sound.h"
#include "../firmware/RetroDesk/src/core/system/motion.h"
#include <math.h>
float simTilt[3] = {0.0f, 0.0f, 1.0f};   // raw "chip" axes, set by sim_main
float simMicHz = 110.0f;                  // the simulated microphone hears this tone (0 = silence)
float simMicLevel = 0.25f;

namespace snd {
bool hwBegin() { return true; }   // the simulator "has" a speaker; sim_main can render to a WAV file
static bool simMicOn = false;
static double micPhase = 0;
bool micAvailable() { return true; }
bool micActive() { return simMicOn; }
bool micStart() { return simMicOn = true; }
int micRead(int16_t *mono, int n, int) {
  if (!simMicOn) return 0;
  static uint32_t rnd = 1;
  for (int i = 0; i < n; i++) {
    rnd = rnd * 1103515245 + 12345;
    float noise = ((int)(rnd >> 16 & 0x7FFF) - 16384) / 16384.0f * 0.02f;
    float v = simMicHz > 0 ? (float)(sin(micPhase) + 0.4 * sin(2 * micPhase) + 0.2 * sin(3 * micPhase)) * simMicLevel : 0;
    micPhase += 2 * M_PI * simMicHz / SAMPLE_RATE;
    mono[i] = (int16_t)((v + noise) * 20000);
  }
  return n;
}
void micStop() { simMicOn = false; }
void micGain(int) {}
}  // namespace snd

namespace motion {
bool hwBegin() { return true; }
bool hwRead(float raw[3]) {
  for (int i = 0; i < 3; i++) raw[i] = simTilt[i];
  return true;
}
}  // namespace motion

namespace plat {
bool startTask(void (*)(void *), void *, uint32_t, int, const char *) { return false; }
static std::map<std::string, int> ints;
static std::map<std::string, std::string> strs;
uint32_t millis() { return simClock; }
void delayMs(uint32_t ms) { simClock += ms; }
void *bigAlloc(size_t n) { return malloc(n); }
void bigFree(void *p) { free(p); }
size_t bigAllocMax() { return simC6 ? 110 * 1024 : 4 * 1024 * 1024; }   // C6: what is left with Wi-Fi + Bluetooth
void log(const char *fmt, ...) {
  va_list a;
  va_start(a, fmt);
  vprintf(fmt, a);
  va_end(a);
  printf("\n");
}
void lock() {}
void unlock() {}
int32_t getInt(const char *k, int32_t def) { return ints.count(k) ? ints[k] : def; }
void setInt(const char *k, int32_t v) { ints[k] = v; }
void getStr(const char *k, char *out, size_t n, const char *def) { snprintf(out, n, "%s", strs.count(k) ? strs[k].c_str() : def); }
void setStr(const char *k, const char *v) { strs[k] = v; }
bool localTime(struct tm *t) {
  memset(t, 0, sizeof(*t));
  t->tm_hour = 14;
  t->tm_min = 27 + simClock / 60000;
  t->tm_year = 126;
  t->tm_mon = 11;
  t->tm_mday = 16;
  return true;
}
void setTime(const struct tm &) {}
void sysInfo(SysInfo &s) {
  s.chip = simC6 ? "ESP32-C6" : "ESP32-S3";
  s.cores = simC6 ? 1 : 2;
  s.cpuMHz = simC6 ? 160 : 240;
  s.heapTotal = simC6 ? 452000 : 327680;
  s.heapFree = simC6 ? 236000 : 214000;
  s.psramTotal = simC6 ? 0 : 8 * 1024 * 1024;
  s.psramFree = simC6 ? 0 : 7600 * 1024;
  s.flashSize = 16 * 1024 * 1024;
  s.tempC = 41.5f;
  s.batteryPct = 78;
  s.batteryV = 3.98f;
  s.charging = false;
  s.uptimeS = 3725 + simClock / 1000;
  s.sdMounted = true;
  s.sdTotal = 15931539456ull;
  s.sdUsed = 2147483648ull;
  s.cpuLoad[0] = -1;
  s.cpuLoad[1] = 12;
}
int batteryPct() { return 78; }
void setBrightness(uint8_t) {}
void restart() {}
void mouseForget() {}
const char *boardName() { return simC6 ? "Waveshare ESP32-C6-Touch-AMOLED-2.16" : "Waveshare ESP32-S3-Touch-AMOLED-2.41 V1"; }
const char *fsRoot() { return "sim_sd"; }
void saveTimeToRtc() {}
const char *displayName() { return simC6 ? "CO5300 AMOLED (QSPI)" : "RM690B0 AMOLED (QSPI)"; }
}  // namespace plat

void simSave(const char *path) {
  FILE *f = fopen(path, "wb");
  fprintf(f, "P6 %d %d 255\n", SIM_W, SIM_H);
  for (uint16_t c : simPanel) {
    uint8_t rgb[3] = {(uint8_t)((c >> 11) << 3), (uint8_t)(((c >> 5) & 63) << 2), (uint8_t)((c & 31) << 3)};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
}

// ---- Wi-Fi simulation -------------------------------------------------------------------------
#include "../firmware/RetroDesk/src/core/system/net.h"
namespace net {
static std::vector<Ap> aps;
static State st = OFF;
static char cur[33] = "", saved[33] = "";
void begin() {}
void poll() {}
bool startScan() {
  aps = {{"Dom_5G", -48, true}, {"Dom", -56, true}, {"Orange_Swiatlowod_A1F2", -71, true}, {"UPC Wi-Free", -77, false}, {"DIRECT-7B-HP Laser", -83, true}};
  return true;
}
bool scanning() { return false; }
const std::vector<Ap> &results() { return aps; }
void connect(const char *s, const char *) {
  snprintf(cur, sizeof(cur), "%s", s);
  snprintf(saved, sizeof(saved), "%s", s);
  st = CONNECTED;
}
void disconnect(bool forget) {
  st = OFF;
  if (forget) saved[0] = 0;
}
State state() { return st; }
const char *ssid() { return cur; }
const char *ip() { return "192.168.1.37"; }
int rssi() { return st == CONNECTED ? -48 : -127; }
const char *savedSsid() { return saved; }
bool timeSynced() { return st == CONNECTED; }

// Fake download: a sample page so the browser can be tested without a network
static FetchResult fres;
static bool fDone = false;
bool fetchStart(const char *url, size_t) {
  fres = FetchResult();
  fres.status = 200;
  fres.url = url;
  fres.contentType = "text/html; charset=utf-8";
  fres.body =
      "<html><head><title>ESP32 – Wikipedia</title><style>body{}</style><script>var x=1<2;</script></head><body>"
      "<h1>ESP32</h1><p><b>ESP32</b> is a series of low-cost, low-power <a href=\"/wiki/System_on_a_chip\">system on a chip</a> "
      "microcontrollers with integrated <a href=\"/wiki/Wi-Fi\">Wi-Fi</a> and dual-mode <a href=\"/wiki/Bluetooth\">Bluetooth</a>. "
      "The series is created and developed by <a href=\"https://www.espressif.com/\">Espressif Systems</a>, a Shanghai-based company.</p>"
      "<img src=x.png alt=\"ESP32 chip\"><h2>Models</h2><ul><li>ESP32-S3 &ndash; dual-core, AI instructions</li>"
      "<li>ESP32-C6 &ndash; RISC-V, Wi-Fi 6, Zigbee &amp; Thread</li><li>ESP32-P4 &ndash; no radio, high performance</li></ul>"
      "<h2>Features</h2><p>Typical modules have 4&nbsp;MB of flash; some add PSRAM. Za&#380;&oacute;&#322;&#263; g&#281;&#347;l&#261; ja&#378;&#324;.</p>"
      "<p>See also: <a href=\"//duckduckgo.com/l/?uddg=https%3A%2F%2Fen.wikipedia.org%2Fwiki%2FESP8266&rut=1\">ESP8266</a></p></body></html>";
  fDone = true;
  return true;
}
bool fetchBusy() { return false; }
bool fetchDone() {
  bool d = fDone;
  fDone = false;
  return d;
}
FetchResult &fetchResult() { return fres; }
}  // namespace net

// ---- streaming network in the simulator -------------------------------------------------------------
// "Radio": any http address streams sim_sd/Music/Pixel Sunrise.mp3 in a loop with ICY titles
// injected every 16000 bytes. Addresses with "aac" answer as an AAC stream (to test the error).
// The radio-browser directory answers with sim_web/radiobrowser.json.
#include "../firmware/RetroDesk/src/core/system/netio.h"
namespace netio {
struct Conn {
  FILE *f = nullptr;
  int metaint = 0, left = 0, songNo = 0;
  bool loop = false;
  std::string pending;   // metadata block waiting to be sent
};
Conn *open(const char *url, Info &info, bool icy) {
  info = Info();
  snprintf(info.url, sizeof(info.url), "%s", url);
  Conn *c = new Conn();
  if (strstr(url, "radio-browser")) {
    c->f = fopen("sim_web/radiobrowser.json", "rb");
    snprintf(info.contentType, sizeof(info.contentType), "application/json");
  } else {
    c->f = fopen("sim_sd/Music/Pixel Sunrise.mp3", "rb");
    c->loop = true;
    snprintf(info.contentType, sizeof(info.contentType), strstr(url, "aac") ? "audio/aacp" : "audio/mpeg");
    snprintf(info.name, sizeof(info.name), "Sim FM");
    info.bitrate = 128;
    if (icy) c->metaint = info.metaint = 16000;
    c->left = c->metaint;
  }
  if (!c->f) {
    delete c;
    info.status = 404;
    snprintf(info.error, sizeof(info.error), "The server answered 404");
    return nullptr;
  }
  info.status = 200;
  return c;
}
int read(Conn *c, uint8_t *buf, int max, int) {
  if (!c) return -1;
  int out = 0;
  while (out < max) {
    if (c->metaint && c->left == 0) {
      if (c->pending.empty()) {
        static const char *songs[] = {"Chip Żółw - Nocna jazda", "RetroDesk Band - Pixel Sunrise", "Kosmiczne Bity - 8-bit Lato"};
        std::string m = std::string("StreamTitle='") + songs[(c->songNo++ / 3) % 3] + "';StreamUrl='';";
        while (m.size() % 16) m += '\0';
        c->pending = std::string(1, (char)(m.size() / 16)) + m;
      }
      int n = std::min((int)c->pending.size(), max - out);
      memcpy(buf + out, c->pending.data(), n);
      c->pending.erase(0, n);
      out += n;
      if (c->pending.empty()) c->left = c->metaint;
      continue;
    }
    int want = max - out;
    if (c->metaint && want > c->left) want = c->left;
    int n = (int)fread(buf + out, 1, want, c->f);
    if (n <= 0) {
      if (!c->loop) return out ? out : -1;
      fseek(c->f, 0, SEEK_SET);
      continue;
    }
    out += n;
    if (c->metaint) c->left -= n;
  }
  return out;
}
void close(Conn *c) {
  if (c && c->f) fclose(c->f);
  delete c;
}
}  // namespace netio

// ---- web panel and updater in the simulator (for the screenshots) -----------------------------------
#include "../firmware/RetroDesk/src/core/system/webpanel.h"
#include "../firmware/RetroDesk/src/core/system/updater.h"
namespace webpanel {
static bool on = false;
bool start() { return on = true; }
void stop() { on = false; }
bool running() { return on; }
const char *code() { return "482915"; }
const char *address() { return "http://192.168.1.50/"; }
void stats(Stats &o) {
  o = Stats();
  o.requests = 14;
  snprintf(o.last, sizeof(o.last), "Received Pixel Sunrise.mp3");
  snprintf(o.transfer, sizeof(o.transfer), "holiday_photos.zip");
  o.done = 3400000;
  o.total = 5600000;
}
}  // namespace webpanel
namespace updater {
static State s = IDLE;
bool canUpdate() { return true; }
void check() { s = LATEST; }
void install() {}
State state() { return s; }
const char *latest() { return "0.7.0"; }
const char *notes() { return ""; }
int progress() { return 0; }
const char *error() { return ""; }
const char *partitionNote() { return "app0"; }
bool newer(const char *, const char *) { return false; }
}  // namespace updater
#include "../firmware/RetroDesk/src/core/system/blekbd.h"
namespace blekbd {
static uint32_t n = 0;
void prepare() {}
bool begin() { return true; }
bool started() { return true; }
bool connected() { return true; }
void key(uint8_t mods, uint8_t usage) { printf("[kbd] key mods %02x usage %02x\n", mods, usage), n++; }
void media(uint16_t usage) { printf("[kbd] media %03x\n", usage), n++; }
uint32_t sent() { return n; }
}  // namespace blekbd
