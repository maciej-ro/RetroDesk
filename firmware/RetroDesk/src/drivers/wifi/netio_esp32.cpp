// RetroDesk – streaming HTTP(S) on the ESP32: a small HTTP/1.0 client on top of WiFiClient.
// HTTP/1.0 keeps the body free of chunked encoding, and Shoutcast/Icecast servers answer it with
// "ICY 200 OK" or "HTTP/1.0 200 OK", both of which are accepted here.
#ifdef ARDUINO
#include "../../core/system/netio.h"
#include "../../core/system/net.h"
#include "../../config/version.h"
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>

namespace netio {

struct Conn {
  bool counted = false;   // counts as an open stream (Wi-Fi power save is off)
  WiFiClient *cli = nullptr;
  WiFiClientSecure *tls = nullptr;
  WiFiClient *plain = nullptr;
};

// Wi-Fi modem sleep (the Arduino default) wakes the radio only every few beacons: round trips
// grow to 100-300 ms and a TCP stream gets barely 128 kbit/s through – the radio kept
// re-buffering. While a stream is open the modem stays awake.
static int openStreams = 0;

static void freeConn(Conn *c) {
  if (!c) return;
  if (c->counted && --openStreams == 0) WiFi.setSleep(true);
  if (c->cli) c->cli->stop();
  delete c->tls;
  delete c->plain;
  delete c;
}

struct Url {
  bool https = false;
  char host[96] = "";
  int port = 80;
  char path[200] = "/";
};
static bool parseUrl(const char *u, Url &out) {
  if (!strncasecmp(u, "https://", 8)) out.https = true, u += 8;
  else if (!strncasecmp(u, "http://", 7)) u += 7;
  else return false;
  out.port = out.https ? 443 : 80;
  const char *slash = strchr(u, '/');
  size_t hl = slash ? (size_t)(slash - u) : strlen(u);
  if (hl == 0 || hl >= sizeof(out.host)) return false;
  memcpy(out.host, u, hl);
  out.host[hl] = 0;
  if (char *colon = strchr(out.host, ':')) {
    *colon = 0;
    out.port = atoi(colon + 1);
  }
  snprintf(out.path, sizeof(out.path), "%s", slash ? slash : "/");
  return true;
}

// One header line (without CR LF); false on timeout or a closed connection
static bool readLine(WiFiClient *c, char *out, int n, uint32_t timeoutMs) {
  int len = 0;
  uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    if (!c->available()) {
      if (!c->connected()) return false;
      delay(5);
      continue;
    }
    int ch = c->read();
    if (ch < 0) continue;
    if (ch == '\n') {
      if (len && out[len - 1] == '\r') len--;
      out[len] = 0;
      return true;
    }
    if (len < n - 1) out[len++] = (char)ch;
  }
  return false;
}

static bool isPlaylist(const Info &i, const char *url) {
  const char *ct = i.contentType;
  if (strcasestr(ct, "mpegurl") || strcasestr(ct, "scpls") || strcasestr(ct, "x-pls")) return true;
  const char *q = strchr(url, '?');
  size_t n = q ? (size_t)(q - url) : strlen(url);
  return (n > 4 && (!strncasecmp(url + n - 4, ".m3u", 4) || !strncasecmp(url + n - 4, ".pls", 4)));
}

// First stream address in an .m3u or .pls body
static bool playlistEntry(Conn *c, char *out, int n) {
  char line[256];
  uint32_t t0 = millis();
  while (millis() - t0 < 6000 && readLine(c->cli, line, sizeof(line), 4000)) {
    char *p = line;
    while (*p == ' ' || *p == '\t') p++;
    if (!strncasecmp(p, "File", 4)) {   // .pls: File1=http://…
      char *eq = strchr(p, '=');
      if (eq) p = eq + 1;
    }
    if (!strncasecmp(p, "http://", 7) || !strncasecmp(p, "https://", 8)) {
      snprintf(out, n, "%s", p);
      return true;
    }
  }
  return false;
}

Conn *open(const char *urlIn, Info &info, bool icy) {
  info = Info();
  char url[256];
  snprintf(url, sizeof(url), "%s", urlIn);
  if (net::state() != net::CONNECTED) {
    info.status = -1;
    snprintf(info.error, sizeof(info.error), "Wi-Fi is not connected");
    return nullptr;
  }
  for (int hop = 0; hop < 6; hop++) {
    Url u;
    if (!parseUrl(url, u)) {
      info.status = -2;
      snprintf(info.error, sizeof(info.error), "Not an http(s) address");
      return nullptr;
    }
    Conn *c = new Conn();
    if (u.https) {
      c->tls = new WiFiClientSecure();
      c->tls->setInsecure();   // no certificate store on the device
      c->cli = c->tls;
    } else
      c->cli = c->plain = new WiFiClient();
    Serial.printf("[netio] %s  heap %u\n", url, (unsigned)ESP.getFreeHeap());
    if (openStreams == 0) WiFi.setSleep(false);   // also faster connecting / TLS handshakes
    if (!c->cli->connect(u.host, u.port, 8000)) {
      if (openStreams == 0) WiFi.setSleep(true);
      freeConn(c);
      info.status = -3;
      snprintf(info.error, sizeof(info.error), "Cannot connect to %.40s", u.host);
      return nullptr;
    }
    c->cli->printf("GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: RetroDesk/" RD_VERSION "\r\nAccept: */*\r\n%sConnection: close\r\n\r\n", u.path, u.host,
                   icy ? "Icy-MetaData: 1\r\n" : "");
    char line[256];
    if (!readLine(c->cli, line, sizeof(line), 8000)) {
      freeConn(c);
      info.status = -4;
      snprintf(info.error, sizeof(info.error), "No answer from %.40s", u.host);
      return nullptr;
    }
    // "HTTP/1.1 200 OK" or "ICY 200 OK"
    const char *sp = strchr(line, ' ');
    info.status = sp ? atoi(sp + 1) : 0;
    char location[256] = "";
    info.metaint = 0;
    info.length = -1;
    info.contentType[0] = 0;
    while (readLine(c->cli, line, sizeof(line), 5000) && line[0]) {
      char *colon = strchr(line, ':');
      if (!colon) continue;
      *colon = 0;
      char *v = colon + 1;
      while (*v == ' ') v++;
      if (!strcasecmp(line, "location")) snprintf(location, sizeof(location), "%s", v);
      else if (!strcasecmp(line, "content-type")) snprintf(info.contentType, sizeof(info.contentType), "%s", v);
      else if (!strcasecmp(line, "content-length")) info.length = atoi(v);
      else if (!strcasecmp(line, "icy-metaint")) info.metaint = atoi(v);
      else if (!strcasecmp(line, "icy-name")) snprintf(info.name, sizeof(info.name), "%s", v);
      else if (!strcasecmp(line, "icy-br")) info.bitrate = atoi(v);
    }
    snprintf(info.url, sizeof(info.url), "%s", url);
    if (info.status >= 300 && info.status < 400 && location[0]) {
      freeConn(c);
      if (location[0] == '/') snprintf(url, sizeof(url), "%s://%.60s:%d%.180s", u.https ? "https" : "http", u.host, u.port, location);
      else snprintf(url, sizeof(url), "%s", location);
      continue;
    }
    if (info.status != 200) {
      freeConn(c);
      snprintf(info.error, sizeof(info.error), "The server answered %d", info.status);
      return nullptr;
    }
    if (isPlaylist(info, url)) {
      char next[256];
      bool ok = playlistEntry(c, next, sizeof(next));
      freeConn(c);
      if (!ok) {
        snprintf(info.error, sizeof(info.error), "Empty playlist");
        return nullptr;
      }
      snprintf(url, sizeof(url), "%s", next);
      continue;
    }
    c->counted = true;
    if (openStreams++ == 0) WiFi.setSleep(false);
    return c;
  }
  snprintf(info.error, sizeof(info.error), "Too many redirects");
  return nullptr;
}

int read(Conn *c, uint8_t *buf, int max, int timeoutMs) {
  if (!c || !c->cli) return -1;
  uint32_t t0 = millis();
  for (;;) {
    int av = c->cli->available();
    if (av > 0) {
      int n = c->cli->read(buf, av < max ? av : max);
      return n < 0 ? -1 : n;
    }
    if (!c->cli->connected()) return -1;
    if ((int)(millis() - t0) >= timeoutMs) return 0;
    delay(3);
  }
}

void close(Conn *c) { freeConn(c); }

}  // namespace netio
#endif
