// RetroDesk – voice recorder engine: microphone (16 kHz mono) -> WAV file on the SD card.
// A background task reads the microphone and writes the file, so recording goes on while the
// desktop is busy or the Recorder window is minimized. Formats: plain 16-bit PCM (plays
// everywhere, ~115 MB per hour) or IMA ADPCM (4 bits per sample, ~29 MB per hour).
// VOX: records only while someone speaks (silence longer than 2 s is skipped).
#pragma once
#include <stdint.h>

namespace recorder {
enum Format : uint8_t { PCM16, ADPCM };

bool start(const char *path, Format fmt, bool vox);
void togglePause();
void stop();

struct Status {
  bool active;        // a file is open
  bool paused;
  bool voxQuiet;      // VOX is waiting for a voice
  uint32_t ms;        // length of what was recorded
  uint32_t bytes;     // file size so far
  int level;          // 0..100 current peak
  char path[160];
  char error[64];     // why the last recording stopped (empty = fine)
};
void status(Status &out);
// The last n peak levels (0..100, one per 32 ms), oldest first – for the scrolling waveform
void history(uint8_t *out, int n);
void setVoxThreshold(int level);   // 1..100, default 6

// Simulator only: do the work of the background task
void pump(int steps);
}  // namespace recorder
