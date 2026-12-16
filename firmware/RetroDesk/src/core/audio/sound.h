// RetroDesk – sound: a tiny 4-voice chip-style synthesizer for desktop and game sounds.
// The synthesizer is plain C++; the board driver (drivers/audio) pulls samples with render().
#pragma once
#include <stdint.h>

namespace snd {

enum Effect : uint8_t {
  // desktop
  S_STARTUP, S_CLICK, S_OPEN, S_CLOSE, S_MINIMIZE, S_ERROR, S_NOTIFY, S_KEY, S_TRASH, S_MENU,
  // games
  S_BOUNCE, S_BRICK, S_LOSE, S_WIN, S_SHOOT, S_EXPLODE, S_REVEAL, S_FLAG, S_BOOM, S_HIT,
  // apps (always play, like game sounds)
  S_TICK, S_TOCK, S_ALARM, S_TIMER, S_EAT, S_HAPPY, S_SAD, S_ROLL, S_GOAL,
  S_COUNT
};
enum Wave : uint8_t { SQUARE, TRIANGLE, SAW, NOISE, SINE };

void begin();                      // starts the speaker driver (if the board has one)
bool available();                  // true when a speaker is working
void play(Effect e);               // desktop sounds respect the "Desktop sounds" setting
void tone(int hz, int ms, Wave w = SQUARE, int vol = 70);   // vol 0..100 (VScript `beep`)
void stopAll();
void setVolume(int pct);           // 0..100, master volume
int volume();
void setDesktopSounds(bool on);
bool desktopSounds();
const char *effectName(int e);     // "click", "win", … (VScript `sound "win"`)
int effectByName(const char *name);  // -1 if unknown

// For the driver: fill `frames` stereo frames (L, R interleaved) at SAMPLE_RATE.
// Returns false when everything is silent (the buffer is zeroed).
static const int SAMPLE_RATE = 16000;
bool render(int16_t *out, int frames);

// Microphone (16 kHz mono). micStart() returns false when the board has none.
bool micAvailable();
bool micStart();
int micRead(int16_t *mono, int maxSamples, int timeoutMs);   // samples read (blocks up to timeoutMs)
void micStop();

// Implemented by the board driver (drivers/audio) or the simulator.
bool hwBegin();
}  // namespace snd
