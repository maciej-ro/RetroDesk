// RetroDesk – music player engine shared by the Music and Internet Radio apps.
// MP3 from the SD card or from an internet stream, decoded with the fixed-point Helix decoder in a
// background task (the ESP32-C6 has no FPU). Only one thing plays at a time: starting a file stops
// the radio and the other way round. Playback goes on when the app window is minimized.
#pragma once
#include <stdint.h>

namespace player {
enum State : uint8_t { IDLE, CONNECTING, BUFFERING, PLAYING, PAUSED, ENDED, FAILED };
enum Kind : uint8_t { NONE, LOCAL, RADIO };

bool playFile(const char *path);
bool playUrl(const char *url, const char *stationName);
void stop();
void togglePause();        // the radio stops and reconnects on resume (a live stream cannot wait)
void seek(float fraction); // files only, 0..1

struct Info {
  State state;
  Kind kind;
  char title[96];          // ID3 title / file name, or the station's current song
  char artist[64];
  char album[64];
  char station[64];        // radio: station name
  char source[200];        // file path or stream address
  char error[64];
  uint32_t posMs, durMs;   // durMs = 0 when unknown (radio)
  int bitrate;             // kbit/s
  int sampleRate, channels;
  int bufferPct;           // radio: how full the network buffer is
  int refillPct;           // radio: playback (re)starts when the buffer reaches this
  int bufferKB;            // radio: buffer size
  int netKbps;             // radio: what the network delivered in the last 5 s
  uint32_t dropouts;       // radio: times the buffer ran empty
};
void info(Info &out);
State state();
Kind kind();
uint32_t changes();        // increases when the title, state or error changes (redraw then)
void levels(int &left, int &right);   // peak levels 0..100 since the last call (VU meter)
bool takeEnded();          // true once after a file played to its end (play the next one)

// Simulator only: do a slice of the work that the background task does on the board.
void pump(int steps, bool drain = true);

// Parsers, public for testing
bool parseStreamTitle(const char *meta, char *out, int n);   // "StreamTitle='…';"
}  // namespace player
