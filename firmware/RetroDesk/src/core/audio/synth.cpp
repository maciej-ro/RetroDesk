// RetroDesk – sound: effect definitions and the 4-voice synthesizer (no hardware code here).
#include "sound.h"
#include "../system/platform.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

namespace snd {

// One step of an effect: a tone (optionally sliding from f0 to f1 Hz) for `ms` milliseconds.
struct Seg {
  uint16_t f0, f1, ms;
  uint8_t wave, vol;   // vol 0..255, 0 = pause
  uint8_t decay;       // 1 = fade out during the step
};
static const Seg END = {0, 0, 0, 0, 0, 0};

// ---- the effects --------------------------------------------------------------------------------
static const Seg FX_STARTUP[] = {{523, 523, 110, TRIANGLE, 150, 0}, {659, 659, 110, TRIANGLE, 150, 0}, {784, 784, 110, TRIANGLE, 150, 0},
                                 {1047, 1047, 420, TRIANGLE, 170, 1}, END};
static const Seg FX_CLICK[] = {{1800, 1200, 14, SQUARE, 60, 1}, END};
static const Seg FX_OPEN[] = {{420, 900, 70, TRIANGLE, 150, 0}, {900, 900, 30, TRIANGLE, 120, 1}, END};
static const Seg FX_CLOSE[] = {{900, 420, 70, TRIANGLE, 150, 0}, {420, 420, 30, TRIANGLE, 120, 1}, END};
static const Seg FX_MINIMIZE[] = {{760, 300, 110, TRIANGLE, 140, 1}, END};
static const Seg FX_ERROR[] = {{220, 220, 120, SQUARE, 110, 0}, {0, 0, 40, SQUARE, 0, 0}, {196, 196, 220, SQUARE, 110, 1}, END};
static const Seg FX_NOTIFY[] = {{880, 880, 80, SINE, 200, 0}, {1320, 1320, 220, SINE, 200, 1}, END};
static const Seg FX_KEY[] = {{2600, 2600, 5, SQUARE, 35, 1}, {4000, 4000, 8, NOISE, 30, 1}, END};
static const Seg FX_TRASH[] = {{3000, 800, 160, NOISE, 110, 1}, END};
static const Seg FX_MENU[] = {{1200, 1500, 18, TRIANGLE, 90, 1}, END};
static const Seg FX_BOUNCE[] = {{620, 620, 28, SQUARE, 110, 1}, END};
static const Seg FX_BRICK[] = {{900, 1250, 40, SQUARE, 110, 1}, END};
static const Seg FX_LOSE[] = {{440, 110, 450, SQUARE, 120, 1}, END};
static const Seg FX_WIN[] = {{523, 523, 70, SQUARE, 110, 0}, {659, 659, 70, SQUARE, 110, 0}, {784, 784, 70, SQUARE, 110, 0},
                             {1047, 1047, 300, SQUARE, 120, 1}, END};
static const Seg FX_SHOOT[] = {{1500, 300, 90, SQUARE, 70, 1}, END};
static const Seg FX_EXPLODE[] = {{2000, 300, 260, NOISE, 140, 1}, END};
static const Seg FX_REVEAL[] = {{1250, 1250, 16, TRIANGLE, 90, 1}, END};
static const Seg FX_FLAG[] = {{1000, 1000, 30, SQUARE, 80, 0}, {1500, 1500, 40, SQUARE, 80, 1}, END};
static const Seg FX_BOOM[] = {{1500, 120, 650, NOISE, 200, 1}, END};
static const Seg FX_HIT[] = {{300, 120, 180, SAW, 140, 1}, END};

static const Seg FX_TICK[] = {{1600, 1600, 18, SQUARE, 110, 1}, END};
static const Seg FX_TOCK[] = {{2400, 2400, 26, SQUARE, 150, 1}, END};
static const Seg FX_ALARM[] = {{988, 988, 120, SQUARE, 140, 0}, {0, 0, 60, SQUARE, 0, 0}, {988, 988, 120, SQUARE, 140, 0}, {0, 0, 60, SQUARE, 0, 0},
                               {1319, 1319, 300, SQUARE, 150, 1}, END};
static const Seg FX_TIMER[] = {{1047, 1047, 160, SINE, 220, 1}, {1319, 1319, 160, SINE, 220, 1}, {1568, 1568, 420, SINE, 230, 1}, END};
static const Seg FX_EAT[] = {{500, 700, 50, TRIANGLE, 140, 0}, {0, 0, 30, SQUARE, 0, 0}, {520, 760, 50, TRIANGLE, 140, 1}, END};
static const Seg FX_HAPPY[] = {{784, 784, 70, TRIANGLE, 150, 0}, {988, 988, 70, TRIANGLE, 150, 0}, {1175, 1568, 160, TRIANGLE, 160, 1}, END};
static const Seg FX_SAD[] = {{440, 392, 200, TRIANGLE, 130, 0}, {392, 330, 320, TRIANGLE, 130, 1}, END};
static const Seg FX_ROLL[] = {{180, 140, 60, NOISE, 50, 1}, END};
static const Seg FX_GOAL[] = {{660, 660, 60, SQUARE, 110, 0}, {880, 880, 60, SQUARE, 110, 0}, {1320, 1760, 260, SQUARE, 120, 1}, END};

static const Seg *const FX[S_COUNT] = {FX_STARTUP, FX_CLICK, FX_OPEN, FX_CLOSE, FX_MINIMIZE, FX_ERROR, FX_NOTIFY, FX_KEY, FX_TRASH, FX_MENU,
                                       FX_BOUNCE, FX_BRICK, FX_LOSE, FX_WIN, FX_SHOOT, FX_EXPLODE, FX_REVEAL, FX_FLAG, FX_BOOM, FX_HIT,
                                       FX_TICK, FX_TOCK, FX_ALARM, FX_TIMER, FX_EAT, FX_HAPPY, FX_SAD, FX_ROLL, FX_GOAL};
static const char *const NAMES[S_COUNT] = {"startup", "click", "open", "close", "minimize", "error", "notify", "key", "trash", "menu",
                                           "bounce", "brick", "lose", "win", "shoot", "explode", "reveal", "flag", "boom", "hit",
                                           "tick", "tock", "alarm", "timer", "eat", "happy", "sad", "roll", "goal"};

const char *effectName(int e) { return e >= 0 && e < S_COUNT ? NAMES[e] : ""; }
int effectByName(const char *n) {
  for (int i = 0; i < S_COUNT; i++)
    if (!strcmp(n, NAMES[i])) return i;
  return -1;
}

// ---- state ------------------------------------------------------------------------------------------
static const int VOICES = 4;
struct Voice {
  Seg own[2];          // for tone()
  const Seg *seg = nullptr;
  uint32_t pos = 0, len = 0;   // samples into / length of the current step
  uint32_t phase = 0, inc = 0;
  uint16_t lfsr = 0xACE1;
  int16_t noiseVal = 0;
  uint32_t age = 0;
};
static Voice voices[VOICES];
static uint32_t ageCounter = 0;

struct Trigger {
  const Seg *seg;
  Seg own[2];
  bool isTone;
};
static Trigger queue[8];
static volatile uint8_t qHead = 0, qTail = 0;
static volatile bool stopReq = false;

static int masterPct = 60;
static int32_t gain = 0;   // 0..256 after the volume curve
static bool deskOn = true, hwOk = false;
static int16_t sineTab[256];

static void updateGain() { gain = masterPct * masterPct * 180 / 10000; }   // gentle curve, max ~70 %

void begin() {
  for (int i = 0; i < 256; i++) sineTab[i] = (int16_t)(sinf(i * 6.2831853f / 256) * 32767);
  masterPct = plat::getInt("volume", 60);
  deskOn = plat::getInt("sysSounds", 1) != 0;
  updateGain();
  hwOk = hwBegin();
  plat::log("[snd] speaker %s", hwOk ? "ready" : "not available");
}
bool available() { return hwOk; }
void setVolume(int pct) {
  masterPct = pct < 0 ? 0 : pct > 100 ? 100 : pct;
  updateGain();
}
int volume() { return masterPct; }
void setDesktopSounds(bool on) { deskOn = on; }
bool desktopSounds() { return deskOn; }

static void push(const Trigger &t) {
  plat::lock();
  uint8_t next = (qHead + 1) & 7;
  if (next != qTail) {   // drop the sound if the queue is full
    queue[qHead] = t;
    qHead = next;
  }
  plat::unlock();
}

void play(Effect e) {
  if (e >= S_COUNT || !hwOk || masterPct == 0) return;
  if (e < S_BOUNCE && !deskOn) return;   // desktop sounds can be switched off in Settings
  Trigger t;
  t.seg = FX[e];
  t.isTone = false;
  push(t);
}

void tone(int hz, int ms, Wave w, int vol) {
  if (!hwOk || masterPct == 0 || ms <= 0) return;
  if (hz < 20) hz = 20;
  if (hz > 8000) hz = 8000;   // half the sample rate
  if (ms > 5000) ms = 5000;
  vol = vol < 0 ? 0 : vol > 100 ? 100 : vol;
  Trigger t;
  t.isTone = true;
  t.own[0] = {(uint16_t)hz, (uint16_t)hz, (uint16_t)ms, (uint8_t)w, (uint8_t)(vol * 2), 0};
  t.own[1] = END;
  t.seg = nullptr;
  push(t);
}

void stopAll() { stopReq = true; }

// ---- synthesis ------------------------------------------------------------------------------------
static void startSeg(Voice &v) {
  v.pos = 0;
  v.len = (uint32_t)v.seg->ms * SAMPLE_RATE / 1000;
  if (v.len == 0) v.len = 1;
}
static inline uint32_t incFor(uint32_t hz) { return (uint32_t)(((uint64_t)hz << 32) / SAMPLE_RATE); }

bool render(int16_t *out, int frames) {
  if (stopReq) {
    stopReq = false;
    for (auto &v : voices) v.seg = nullptr;
    plat::lock();
    qTail = qHead;
    plat::unlock();
  }
  // take new sounds from the queue: a free voice, or the oldest one
  while (true) {
    plat::lock();
    bool any = qTail != qHead;
    Trigger t;
    if (any) {
      t = queue[qTail];
      qTail = (qTail + 1) & 7;
    }
    plat::unlock();
    if (!any) break;
    Voice *best = nullptr;
    for (auto &v : voices)
      if (!v.seg) {
        best = &v;
        break;
      }
    if (!best) {
      best = &voices[0];
      for (auto &v : voices)
        if (v.age < best->age) best = &v;
    }
    if (t.isTone) {
      memcpy(best->own, t.own, sizeof(best->own));
      best->seg = best->own;
    } else
      best->seg = t.seg;
    best->age = ++ageCounter;
    best->phase = 0;
    startSeg(*best);
  }

  bool active = false;
  for (auto &v : voices)
    if (v.seg) active = true;
  if (!active || gain == 0) {
    memset(out, 0, (size_t)frames * 4);
    return false;
  }

  for (int i = 0; i < frames; i++) {
    int32_t mix = 0;
    for (auto &v : voices) {
      if (!v.seg) continue;
      const Seg &s = *v.seg;
      if ((i & 15) == 0 || v.pos == 0) {   // sliding pitch: update the step size every 16 samples
        uint32_t f = s.f0 + (int32_t)((int64_t)((int32_t)s.f1 - (int32_t)s.f0) * (int32_t)v.pos / (int32_t)v.len);
        v.inc = incFor(f);
      }
      uint32_t prev = v.phase;
      v.phase += v.inc;
      int32_t w;
      switch (s.wave) {
        case SQUARE: w = (v.phase & 0x80000000u) ? -26000 : 26000; break;
        case TRIANGLE: {
          uint32_t p = v.phase >> 16;   // 0..65535
          w = p < 32768 ? (int32_t)p * 2 - 32767 : 32767 - ((int32_t)p - 32768) * 2;
          break;
        }
        case SAW: w = (int32_t)(v.phase >> 16) - 32768; break;
        case NOISE:
          if (v.phase < prev) {   // new random value at the "frequency" rate
            uint16_t bit = ((v.lfsr >> 0) ^ (v.lfsr >> 2) ^ (v.lfsr >> 3) ^ (v.lfsr >> 5)) & 1;
            v.lfsr = (v.lfsr >> 1) | (bit << 15);
            v.noiseVal = (int16_t)v.lfsr;
          }
          w = v.noiseVal;
          break;
        default: w = sineTab[v.phase >> 24];
      }
      // envelope: 2 ms attack and release against clicks, optional fade-out
      int32_t env = 256;
      const uint32_t ramp = SAMPLE_RATE / 500;
      if (v.pos < ramp) env = v.pos * 256 / ramp;
      if (v.len - v.pos < ramp) {
        int32_t r = (v.len - v.pos) * 256 / ramp;
        if (r < env) env = r;
      }
      if (s.decay) {
        int32_t d = 256 - (int32_t)((uint64_t)v.pos * 256 / v.len);
        env = env * d * d / 65536;
      }
      mix += (w * s.vol / 256) * env / 256;
      if (++v.pos >= v.len) {
        v.seg++;
        if (v.seg->ms == 0) v.seg = nullptr;
        else startSeg(v);
      }
    }
    mix = mix * gain / 256;
    if (mix > 32767) mix = 32767;
    if (mix < -32768) mix = -32768;
    out[i * 2] = out[i * 2 + 1] = (int16_t)mix;
  }
  return true;
}

// ---- music stream ---------------------------------------------------------------------------------
// A mono ring buffer: the decoder task writes, the audio task reads (single producer, single consumer).
static const int RING_FRAMES = 4096;   // 93 ms at 44.1 kHz, 8 KB
static int16_t *sRing = nullptr;
static volatile uint32_t sHead = 0, sTail = 0, sUnder = 0;
static volatile int sRate = 0;
static volatile bool sOpen = false;

bool streamOpen(int rate) {
  if (!hwOk || rate < 8000 || rate > 48000) return false;
  if (micActive()) return false;
  if (!sRing) sRing = (int16_t *)malloc(RING_FRAMES * 2);   // kept once allocated
  if (!sRing) return false;
  sTail = sHead;
  sRate = rate;
  sOpen = true;
  return true;
}
void streamClose() {
  sOpen = false;
  sRate = 0;
}
bool streaming() { return sOpen; }
int streamRate() { return sRate; }
int outputRate() { return sOpen ? sRate : SAMPLE_RATE; }
int streamQueued() { return sOpen ? (int)(sHead - sTail) : 0; }
void streamFlush() { sTail = sHead; }
uint32_t streamUnderruns() { return sUnder; }

int streamWrite(const int16_t *pcm, int frames, int channels, int timeoutMs) {
  if (!sOpen) return 0;
  int done = 0;
  uint32_t t0 = plat::millis();
  while (done < frames) {
    int room = RING_FRAMES - (int)(sHead - sTail);
    if (room <= 0) {
      if ((int)(plat::millis() - t0) >= timeoutMs) break;
      plat::delayMs(2);
      continue;
    }
    int n = frames - done < room ? frames - done : room;
    uint32_t h = sHead;
    for (int i = 0; i < n; i++) {
      int32_t v = channels == 2 ? ((int32_t)pcm[(done + i) * 2] + pcm[(done + i) * 2 + 1]) >> 1 : pcm[done + i];
      sRing[(h + i) % RING_FRAMES] = (int16_t)v;
    }
    sHead = h + n;   // publish after the samples are written
    done += n;
  }
  return done;
}

bool renderOut(int16_t *out, int frames, int rate) {
  if (!sOpen && rate == SAMPLE_RATE) return render(out, frames);
  // effects: rendered at 16 kHz and stretched to the output rate (nearest sample is fine for beeps)
  static int16_t fx[2 * 400];   // 160 output frames at 8 kHz need 320
  static uint32_t frac = 0;
  uint32_t need = (frac + (uint32_t)frames * SAMPLE_RATE);
  int n16 = need / (uint32_t)rate;
  frac = need % (uint32_t)rate;
  if (n16 > 400) n16 = 400;
  bool fxOn = n16 > 0 && render(fx, n16);
  bool any = fxOn;
  int32_t mg = masterPct * masterPct * 256 / 10000;   // music volume: 0..256, full scale at 100 %
  uint32_t t = sTail, h = sHead;
  bool streamOn = sOpen;
  for (int i = 0; i < frames; i++) {
    int32_t v = fxOn ? fx[(i * n16 / frames) * 2] : 0;
    if (streamOn) {
      if (t != h) {
        v += (int32_t)sRing[t % RING_FRAMES] * mg / 256;
        t++;
        any = true;
      } else if (i == 0)
        sUnder = sUnder + 1;
    }
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32768;
    out[i * 2] = out[i * 2 + 1] = (int16_t)v;
  }
  if (streamOn) sTail = t;
  return any;
}

}  // namespace snd
