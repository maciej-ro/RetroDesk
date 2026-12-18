// RetroDesk – updates over Wi-Fi on the ESP32 (see core/system/updater.h).
#ifdef ARDUINO
#include "../../core/system/updater.h"
#include "../../core/system/net.h"
#include "../../core/system/netio.h"
#include "../../core/system/platform.h"
#include "../../core/audio/player.h"
#include "../../config/version.h"
#include <Arduino.h>
#include <HTTPUpdate.h>
#include <WiFiClientSecure.h>
#include <esp_ota_ops.h>
#include <string.h>

namespace updater {
static const char *BASE = "https://maciej-ro.github.io/RetroDesk/firmware/";
#if CONFIG_IDF_TARGET_ESP32C6
static const char *BIN_PATH = "RetroDesk.bin";
#else
static const char *BIN_PATH = "esp32s3_amoled241/RetroDesk.bin";
#endif

static volatile State st = IDLE;
static volatile int pct = 0;
static char ver[24] = "", note[96] = "", err[80] = "";

bool canUpdate() { return esp_ota_get_next_update_partition(nullptr) != nullptr; }

bool newer(const char *a, const char *b) {
  int x[3] = {0}, y[3] = {0};
  sscanf(a, "%d.%d.%d", &x[0], &x[1], &x[2]);
  sscanf(b, "%d.%d.%d", &y[0], &y[1], &y[2]);
  for (int i = 0; i < 3; i++)
    if (x[i] != y[i]) return x[i] > y[i];
  return false;
}

static void field(const char *json, const char *key, char *out, int n) {
  out[0] = 0;
  char k[24];
  snprintf(k, sizeof(k), "\"%s\"", key);
  const char *p = strstr(json, k);
  if (!p || !(p = strchr(p + strlen(k), '"'))) return;
  p++;
  int i = 0;
  while (*p && *p != '"' && i < n - 1) out[i++] = *p++;
  out[i] = 0;
}

static void checkTask(void *) {
  String url = String(BASE) + "version.json";
  netio::Info ni;
  netio::Conn *c = netio::open(url.c_str(), ni, false);
  if (!c) {
    snprintf(err, sizeof(err), "%s", ni.error[0] ? ni.error : "The website is not reachable");
    st = FAILED;
    return;
  }
  char body[512];
  int len = 0;
  for (int i = 0; i < 50 && len < (int)sizeof(body) - 1; i++) {
    int n = netio::read(c, (uint8_t *)body + len, sizeof(body) - 1 - len, 400);
    if (n < 0) break;
    len += n;
  }
  netio::close(c);
  body[len] = 0;
  field(body, "version", ver, sizeof(ver));
  field(body, "notes", note, sizeof(note));
  if (!ver[0]) {
    snprintf(err, sizeof(err), "Could not read the version file");
    st = FAILED;
    return;
  }
  st = newer(ver, RD_VERSION) ? AVAILABLE : LATEST;
}

static void installTask(void *) {
  player::stop();   // free memory and CPU for the download
  WiFiClientSecure client;
  client.setInsecure();
  httpUpdate.rebootOnUpdate(false);
  httpUpdate.onProgress([](int done, int total) { pct = total > 0 ? (int)((int64_t)done * 100 / total) : 0; });
  String url = String(BASE) + BIN_PATH;
  plat::log("[update] installing %s", url.c_str());
  t_httpUpdate_return r = httpUpdate.update(client, url);
  if (r == HTTP_UPDATE_OK) {
    st = DONE;
    pct = 100;
    plat::log("[update] done, restarting");
    delay(1500);
    ESP.restart();
  }
  snprintf(err, sizeof(err), "%s", httpUpdate.getLastErrorString().c_str());
  st = FAILED;
}

void check() {
  if (st == CHECKING || st == INSTALLING) return;
  if (net::state() != net::CONNECTED) {
    snprintf(err, sizeof(err), "Connect to Wi-Fi first");
    st = FAILED;
    return;
  }
  err[0] = 0;
  st = CHECKING;
  if (!plat::startTask(checkTask, nullptr, 12288, 2, "updcheck")) st = FAILED;
}
void install() {
  if (st == INSTALLING || !canUpdate()) return;
  err[0] = 0;
  pct = 0;
  st = INSTALLING;
  if (!plat::startTask(installTask, nullptr, 16384, 3, "update")) st = FAILED;
}
State state() { return st; }
const char *latest() { return ver; }
const char *notes() { return note; }
int progress() { return pct; }
const char *error() { return err; }
const char *partitionNote() {
  const esp_partition_t *p = esp_ota_get_running_partition();
  return p ? p->label : "?";
}
}  // namespace updater
#endif
