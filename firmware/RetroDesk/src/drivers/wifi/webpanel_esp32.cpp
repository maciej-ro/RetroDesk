// RetroDesk – web panel on the ESP32 (see core/system/webpanel.h): Arduino WebServer in its own
// task, files through the VFS (the SD card), firmware through the Update library (OTA).
#ifdef ARDUINO
#include "../../core/system/webpanel.h"
#include "../../core/system/fs.h"
#include "../../core/gfx/display.h"
#include "../../core/system/net.h"
#include "../../core/system/platform.h"
#include "../../config/version.h"
#include "webpanel_page.h"
#include <Arduino.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <WebServer.h>
#include <esp_ota_ops.h>
#include <esp_random.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

namespace webpanel {

static WebServer *srv = nullptr;
static volatile bool runFlag = false, taskAlive = false, restartSoon = false;
static char theCode[8] = "";
static char addr[48] = "";
static Stats st = {};

#if CONFIG_IDF_TARGET_ESP32C6
static const char *FIRMWARE_FILE = "RetroDesk.bin (ESP32-C6 2.16)";
#else
static const char *FIRMWARE_FILE = "esp32s3_amoled241/RetroDesk.bin (ESP32-S3 2.41)";
#endif

static void note(const char *fmt, const char *arg) {
  plat::lock();
  snprintf(st.last, sizeof(st.last), fmt, arg);
  plat::unlock();
}

static bool authed() {
  st.requests++;
  if (srv->arg("code") == theCode) return true;
  srv->send(403, "text/plain", "Wrong code");
  return false;
}

// "/Music/a.mp3" (as the page sends it) -> "/sd/Music/a.mp3"; refuses ".." and empty names
static bool fullPath(const String &rel, char *out, size_t n) {
  if (rel.indexOf("..") >= 0 || rel.indexOf('\\') >= 0) return false;
  const char *r = rel.c_str();
  while (*r == '/') r++;
  if (*r) snprintf(out, n, "%s/%s", fsx::root(), r);
  else snprintf(out, n, "%s", fsx::root());
  size_t len = strlen(out);
  while (len > strlen(fsx::root()) && out[len - 1] == '/') out[--len] = 0;
  return true;
}

static void jsonStr(String &o, const char *s) {
  o += '"';
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') o += '\\', o += *s;
    else if ((uint8_t)*s < 0x20) o += ' ';
    else o += *s;
  }
  o += '"';
}

static void hInfo() {
  if (!authed()) return;
  bool ota = esp_ota_get_next_update_partition(nullptr) != nullptr;
  String o = "{\"version\":\"" RD_VERSION "\",\"board\":";
  jsonStr(o, plat::boardName());
  o += ",\"firmware\":";
  jsonStr(o, FIRMWARE_FILE);
  o += ",\"ota\":";
  o += ota ? "true}" : "false}";
  srv->send(200, "application/json", o);
}

static void hList() {
  if (!authed()) return;
  char p[200];
  if (!fullPath(srv->arg("path"), p, sizeof(p))) return srv->send(400, "text/plain", "Bad path");
  std::vector<fsx::Entry> es;
  if (!fsx::list(p, es)) return srv->send(404, "text/plain", "No such folder (is the SD card in?)");
  String o = "{\"path\":";
  const char *rel = p + strlen(fsx::root());
  jsonStr(o, *rel ? rel : "/");
  uint64_t total = 0, freeB = 0;
  fsx::space(total, freeB);
  o += ",\"total\":" + String((double)total, 0) + ",\"free\":" + String((double)freeB, 0) + ",\"entries\":[";
  bool first = true;
  for (auto &e : es) {
    if (!first) o += ',';
    first = false;
    o += "{\"n\":";
    jsonStr(o, e.name);
    if (e.dir) o += ",\"d\":1}";
    else o += ",\"d\":0,\"s\":" + String(e.size) + "}";
  }
  o += "]}";
  srv->send(200, "application/json", o);
}

static void hDownload() {
  if (!authed()) return;
  char p[200];
  if (!fullPath(srv->arg("path"), p, sizeof(p))) return srv->send(400, "text/plain", "Bad path");
  FILE *f;
  struct stat sb = {};
  {
    display::BusGuard bus;   // the SD card shares the display's bus on the C6
    f = fopen(p, "rb");
    if (f) stat(p, &sb);
  }
  if (!f) return srv->send(404, "text/plain", "Not found");
  plat::lock();
  snprintf(st.transfer, sizeof(st.transfer), "%s", fsx::baseName(p));
  st.done = 0;
  st.total = sb.st_size;
  st.firmware = false;
  plat::unlock();
  srv->setContentLength(sb.st_size);
  String cd = "attachment; filename=\"" + String(fsx::baseName(p)) + "\"";
  srv->sendHeader("Content-Disposition", cd);
  srv->send(200, "application/octet-stream", "");
  uint8_t *b = (uint8_t *)malloc(4096);
  size_t n;
  for (;;) {
    {
      display::BusGuard bus;
      n = b ? fread(b, 1, 4096, f) : 0;
    }
    if (n == 0 || srv->client().write(b, n) != n) break;
    st.done += n;
  }
  free(b);
  {
    display::BusGuard bus;
    fclose(f);
  }
  note("Sent %s", fsx::baseName(p));
  st.transfer[0] = 0;
}

static void hSimple(int what) {   // 0 mkdir, 1 delete, 2 rename
  if (!authed()) return;
  char p[200];
  if (!fullPath(srv->arg("path"), p, sizeof(p)) || !strcmp(p, fsx::root())) return srv->send(400, "text/plain", "Bad path");
  bool ok = false;
  if (what == 0) ok = fsx::makeDir(p), note("New folder %s", fsx::baseName(p));
  else if (what == 1) ok = fsx::removeAll(p), note("Deleted %s", fsx::baseName(p));
  else {
    String to = srv->arg("to");
    if (to.indexOf('/') >= 0 || to.indexOf("..") >= 0 || !to.length()) return srv->send(400, "text/plain", "Bad name");
    char dst[220], dir[200];
    snprintf(dir, sizeof(dir), "%s", p);
    fsx::parent(dir);
    fsx::join(dst, sizeof(dst), dir, to.c_str());
    ok = fsx::renameTo(p, dst);
    note("Renamed to %s", to.c_str());
  }
  srv->send(ok ? 200 : 500, "text/plain", ok ? "OK" : "Failed");
}

// ---- uploads (files and firmware) ---------------------------------------------------------------
static FILE *upFile = nullptr;
static bool upOk = false;
static char upPath[220];
static String upError;

static void uploadData() {
  HTTPUpload &u = srv->upload();
  if (u.status == UPLOAD_FILE_START) {
    upPath[0] = 0;
    upOk = srv->arg("code") == theCode;
    upError = upOk ? "" : "Wrong code";
    char dir[200];
    if (upOk && (!fullPath(srv->arg("path"), dir, sizeof(dir)) || u.filename.indexOf('/') >= 0 || u.filename.indexOf("..") >= 0)) upOk = false, upError = "Bad path";
    if (upOk) {
      fsx::join(upPath, sizeof(upPath), dir, u.filename.c_str());
      display::BusGuard bus;
      upFile = fopen(upPath, "wb");
      if (!upFile) upOk = false, upError = "Cannot create the file (SD card?)";
    }
    plat::lock();
    snprintf(st.transfer, sizeof(st.transfer), "%s", u.filename.c_str());
    st.done = 0;
    st.total = srv->clientContentLength();
    st.firmware = false;
    plat::unlock();
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (upOk) {
      display::BusGuard bus;
      if (fwrite(u.buf, 1, u.currentSize, upFile) != u.currentSize) upOk = false, upError = "The card is full";
    }
    st.done += u.currentSize;
  } else if (u.status == UPLOAD_FILE_END || u.status == UPLOAD_FILE_ABORTED) {
    {
      display::BusGuard bus;
      if (upFile) fclose(upFile);
      upFile = nullptr;
      if (u.status == UPLOAD_FILE_ABORTED) upOk = false, upError = "Upload interrupted";
      if (!upOk && upPath[0]) remove(upPath);   // no half files
    }
    if (upOk) note("Received %s", u.filename.c_str());
    upPath[0] = 0;
    st.transfer[0] = 0;
  }
}
static void uploadDone() {
  st.requests++;
  srv->send(upOk ? 200 : (upError == "Wrong code" ? 403 : 500), "text/plain", upOk ? "OK" : upError);
}

static void firmwareData() {
  HTTPUpload &u = srv->upload();
  if (u.status == UPLOAD_FILE_START) {
    upOk = srv->arg("code") == theCode;
    upError = upOk ? "" : "Wrong code";
    if (upOk && !Update.begin(UPDATE_SIZE_UNKNOWN)) upOk = false, upError = String("No room for an update: ") + Update.errorString();
    plat::lock();
    snprintf(st.transfer, sizeof(st.transfer), "%s", u.filename.c_str());
    st.done = 0;
    st.total = srv->clientContentLength();
    st.firmware = true;
    plat::unlock();
    plat::log("[web] firmware update from %s", u.filename.c_str());
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (upOk && Update.write(u.buf, u.currentSize) != u.currentSize) upOk = false, upError = Update.errorString();
    st.done += u.currentSize;
  } else if (u.status == UPLOAD_FILE_END) {
    // end() checks the image: its size, checksum and that it was built for this chip
    if (upOk && !Update.end(true)) upOk = false, upError = Update.errorString();
    if (!upOk) Update.abort();
    st.transfer[0] = 0;
  } else if (u.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    upOk = false;
    upError = "Upload interrupted";
    st.transfer[0] = 0;
  }
}
static void firmwareDone() {
  st.requests++;
  srv->send(upOk ? 200 : (upError == "Wrong code" ? 403 : 500), "text/plain", upOk ? "OK" : upError);
  if (upOk) {
    note("%s", "Update installed – restarting");
    st.restarting = true;
    restartSoon = true;
  } else
    note("Update failed: %s", upError.c_str());
}

static void taskFn(void *) {
  srv = new WebServer(80);
  srv->on("/", HTTP_GET, []() {
    st.requests++;
    srv->send_P(200, "text/html; charset=utf-8", WEBPANEL_PAGE);
  });
  srv->on("/api/info", HTTP_GET, hInfo);
  srv->on("/api/list", HTTP_GET, hList);
  srv->on("/api/dl", HTTP_GET, hDownload);
  srv->on("/api/mkdir", HTTP_POST, []() { hSimple(0); });
  srv->on("/api/delete", HTTP_POST, []() { hSimple(1); });
  srv->on("/api/rename", HTTP_POST, []() { hSimple(2); });
  srv->on("/api/upload", HTTP_POST, uploadDone, uploadData);
  srv->on("/api/firmware", HTTP_POST, firmwareDone, firmwareData);
  srv->onNotFound([]() { srv->send(404, "text/plain", "Not found"); });
  srv->begin();
  MDNS.begin("retrodesk");
  MDNS.addService("http", "tcp", 80);
  plat::log("[web] panel at %s (retrodesk.local), code %s", addr, theCode);
  while (runFlag) {
    srv->handleClient();
    if (restartSoon) {
      delay(800);   // let the answer reach the browser
      ESP.restart();
    }
    delay(2);
  }
  srv->stop();
  MDNS.end();
  delete srv;
  srv = nullptr;
  taskAlive = false;
}

bool start() {
  if (runFlag) return true;
  if (net::state() != net::CONNECTED) return false;
  snprintf(theCode, sizeof(theCode), "%06u", (unsigned)(esp_random() % 1000000));
  snprintf(addr, sizeof(addr), "http://%s/", net::ip());
  st = Stats();
  snprintf(st.last, sizeof(st.last), "Waiting for a browser");
  runFlag = true;
  taskAlive = true;
  if (!plat::startTask(taskFn, nullptr, 8192, 2, "webpanel")) {
    runFlag = false;
    taskAlive = false;
    return false;
  }
  return true;
}
void stop() {
  runFlag = false;
  for (int i = 0; i < 200 && taskAlive; i++) delay(10);
}
bool running() { return runFlag; }
const char *code() { return theCode; }
const char *address() { return addr; }
void stats(Stats &out) {
  plat::lock();
  out = st;
  plat::unlock();
}
}  // namespace webpanel
#endif
