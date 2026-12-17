// RetroDesk – streaming HTTP(S) connections for the radio and the station directory.
// Unlike net::fetchStart() (one whole page in memory), a connection is read piece by piece,
// so it works for endless audio streams. open() is blocking: call it from a background task.
#pragma once
#include <stdint.h>

namespace netio {
struct Info {
  int status = 0;            // HTTP status; negative = could not connect
  int metaint = 0;           // ICY: metadata block every `metaint` audio bytes (0 = none)
  int length = -1;           // Content-Length, -1 if unknown
  int bitrate = 0;           // icy-br (kbit/s)
  char contentType[48] = "";
  char name[64] = "";        // icy-name
  char url[256] = "";        // final address after redirects and playlists
  char error[64] = "";
};
struct Conn;
// Follows redirects and .m3u / .pls playlists. icy = ask for stream titles (Icy-MetaData: 1).
Conn *open(const char *url, Info &info, bool icy);
// Bytes read (>0); 0 = nothing arrived within timeoutMs; -1 = the connection is closed.
int read(Conn *c, uint8_t *buf, int max, int timeoutMs);
void close(Conn *c);
}  // namespace netio
