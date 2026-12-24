// RetroDesk – voice recorder engine (see recorder.h).
#include "recorder.h"
#include "adpcm.h"
#include "player.h"
#include "sound.h"
#include "../system/platform.h"
#include "../gfx/display.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace recorder {

static const int RATE = 16000;
static const int CHUNK = 512;                 // samples per read (32 ms) = one waveform column
static const int PREROLL = RATE / 4;          // VOX: keep 250 ms before the voice starts
static const uint32_t VOX_HANG = RATE * 2;    // VOX: go on recording 2 s after the voice stops

// shared with the apps (under plat::lock)
static Status pub;
static uint8_t hist[256];
static volatile int histPos = 0;
static volatile bool runFlag = false, pauseFlag = false, manual = false, taskAlive = false;
static volatile int voxThr = 6;

// task state
static FILE *fp = nullptr;
static Format fmt = PCM16;
static bool vox = false, quiet = false;
static uint32_t samples = 0, bytes = 0, quietRun = 0, lastHeader = 0;
static int16_t *pre = nullptr;   // VOX pre-roll, allocated while recording with VOX
static int preLen = 0;
static adpcm::State enc;
static int16_t block[adpcm::BLOCK_SAMPLES];
static int blockLen = 0;
static int histAcc = 0, histPeak = 0;
static char err[64];

static void put16(uint8_t *p, uint16_t v) { p[0] = v & 0xFF, p[1] = v >> 8; }
static void put32(uint8_t *p, uint32_t v) { put16(p, v & 0xFFFF), put16(p + 2, v >> 16); }

static int headerSize() { return fmt == PCM16 ? 44 : 60; }

static void writeHeader() {
  display::BusGuard bus;
  uint8_t h[60];
  uint32_t dataBytes = bytes;
  memcpy(h, "RIFF", 4);
  memcpy(h + 8, "WAVEfmt ", 8);
  if (fmt == PCM16) {
    put32(h + 4, 36 + dataBytes);
    put32(h + 16, 16);
    put16(h + 20, 1);
    put16(h + 22, 1);
    put32(h + 24, RATE);
    put32(h + 28, RATE * 2);
    put16(h + 32, 2);
    put16(h + 34, 16);
    memcpy(h + 36, "data", 4);
    put32(h + 40, dataBytes);
  } else {
    put32(h + 4, 52 + dataBytes);
    put32(h + 16, 20);
    put16(h + 20, 0x11);
    put16(h + 22, 1);
    put32(h + 24, RATE);
    put32(h + 28, RATE * adpcm::BLOCK_BYTES / adpcm::BLOCK_SAMPLES);
    put16(h + 32, adpcm::BLOCK_BYTES);
    put16(h + 34, 4);
    put16(h + 36, 2);
    put16(h + 38, adpcm::BLOCK_SAMPLES);
    memcpy(h + 40, "fact", 4);
    put32(h + 44, 4);
    put32(h + 48, samples);
    memcpy(h + 52, "data", 4);
    put32(h + 56, dataBytes);
  }
  long pos = ftell(fp);
  fseek(fp, 0, SEEK_SET);
  fwrite(h, 1, headerSize(), fp);
  fseek(fp, pos > headerSize() ? pos : headerSize(), SEEK_SET);
}

static void publish() {
  Status s;
  s.active = fp != nullptr;
  s.paused = pauseFlag;
  s.voxQuiet = vox && quiet;
  s.ms = (uint32_t)((uint64_t)samples * 1000 / RATE);
  s.bytes = bytes + (fp ? headerSize() : 0);
  s.level = pub.level;
  memcpy(s.path, pub.path, sizeof(s.path));
  memcpy(s.error, err, sizeof(s.error));
  plat::lock();
  pub = s;
  plat::unlock();
}

static bool writeSamples(const int16_t *p, int n) {
  display::BusGuard bus;   // the SD card shares the display's bus on the C6
  if (fmt == PCM16) {
    size_t w = fwrite(p, 2, n, fp);
    bytes += w * 2;
    samples += w;
    return (int)w == n;
  }
  for (int i = 0; i < n; i++) {
    block[blockLen++] = p[i];
    if (blockLen == adpcm::BLOCK_SAMPLES) {
      uint8_t out[adpcm::BLOCK_BYTES];
      adpcm::encodeBlock(enc, block, out);
      if (fwrite(out, 1, sizeof(out), fp) != sizeof(out)) return false;
      bytes += sizeof(out);
      samples += adpcm::BLOCK_SAMPLES;
      blockLen = 0;
    }
  }
  return true;
}

static void finish() {
  if (!fp) return;
  if (fmt == ADPCM && blockLen) {   // pad the last block with its last sample
    int need = adpcm::BLOCK_SAMPLES - blockLen;
    int16_t pad[adpcm::BLOCK_SAMPLES];
    for (int i = 0; i < need; i++) pad[i] = block[blockLen - 1];
    writeSamples(pad, need);
    samples -= need;   // the fact chunk counts only real samples
  }
  writeHeader();
  {
    display::BusGuard bus;
    fclose(fp);
  }
  fp = nullptr;
  free(pre);
  pre = nullptr;
  snd::micStop();
  plat::log("[rec] saved %s (%u bytes)", pub.path, (unsigned)(bytes + headerSize()));
  publish();
}

static void process(const int16_t *buf, int n) {
  int peak = 0;
  for (int i = 0; i < n; i++) {
    int a = buf[i] < 0 ? -buf[i] : buf[i];
    if (a > peak) peak = a;
  }
  int lvl = peak * 100 / 32768;
  // waveform history: one column per CHUNK samples
  if (lvl > histPeak) histPeak = lvl;
  histAcc += n;
  if (histAcc >= CHUNK) {
    hist[histPos & 255] = (uint8_t)histPeak;
    histPos = histPos + 1;
    histAcc = 0;
    histPeak = 0;
  }
  pub.level = lvl;
  if (pauseFlag) return;
  bool ok = true;
  if (vox) {
    if (lvl >= voxThr) {
      if (quiet) {   // voice again: first the moment before it
        ok = writeSamples(pre, preLen);
        preLen = 0;
        quiet = false;
      }
      quietRun = 0;
    } else
      quietRun += n;
    if (!quiet && quietRun > VOX_HANG) quiet = true;
    if (quiet) {   // keep the last 250 ms
      int keep = preLen + n > PREROLL ? PREROLL - n : preLen;   // n <= CHUNK < PREROLL
      memmove(pre, pre + preLen - keep, keep * 2);
      memcpy(pre + keep, buf, n * 2);
      preLen = keep + n;
      return;
    }
  }
  if (ok) ok = writeSamples(buf, n);
  if (!ok) {
    snprintf(err, sizeof(err), "The card is full or was removed");
    runFlag = false;
  }
  if (samples - lastHeader >= (uint32_t)RATE * 3) {   // every 3 s: a valid file even if the power goes
    writeHeader();
    {
      display::BusGuard bus;
      fflush(fp);
    }
    lastHeader = samples;
  }
}

static bool stepOnce() {
  if (!fp) return false;
  if (!runFlag) {
    finish();
    return false;
  }
  int16_t buf[CHUNK];
  int n = snd::micRead(buf, CHUNK, manual ? 0 : 80);
  if (n > 0) process(buf, n);
  publish();
  return true;
}

static void taskFn(void *) {
  while (stepOnce()) {
  }
  plat::lock();
  taskAlive = false;
  plat::unlock();
}

bool start(const char *path, Format f, bool useVox) {
  if (fp || taskAlive) return false;
  err[0] = 0;
  // the microphone and the music share the audio clocks: stop the music first
  if (snd::streaming()) {
    player::stop();
    for (int i = 0; i < 100 && snd::streaming(); i++) {
      player::pump(1);   // only does something in the simulator
      plat::delayMs(10);
    }
  }
  if (!snd::micStart()) {
    snprintf(err, sizeof(err), snd::micAvailable() ? "The microphone is busy" : "This board has no microphone");
    publish();
    return false;
  }
  if (useVox && !pre) pre = (int16_t *)malloc(PREROLL * 2);
  if (useVox && !pre) {
    snd::micStop();
    snprintf(err, sizeof(err), "Not enough memory");
    publish();
    return false;
  }
  {
    display::BusGuard bus;
    fp = fopen(path, "wb");
    if (fp) setvbuf(fp, nullptr, _IOFBF, 4096);   // fewer, larger writes to the card
  }
  if (!fp) {
    snd::micStop();
    snprintf(err, sizeof(err), "Cannot create the file (SD card?)");
    publish();
    return false;
  }
  fmt = f;
  vox = useVox;
  quiet = useVox;   // with VOX wait for a voice first
  samples = bytes = quietRun = lastHeader = 0;
  preLen = blockLen = histAcc = histPeak = 0;
  enc = adpcm::State();
  snprintf(pub.path, sizeof(pub.path), "%s", path);
  pauseFlag = false;
  writeHeader();
  runFlag = true;
  publish();
  plat::log("[rec] recording %s (%s%s)", path, f == PCM16 ? "PCM" : "ADPCM", useVox ? ", VOX" : "");
  taskAlive = true;
  if (!plat::startTask(taskFn, nullptr, 6144, 3, "recorder")) {
    taskAlive = false;
    manual = true;
  }
  return true;
}

void togglePause() { pauseFlag = !pauseFlag; }

void stop() {
  runFlag = false;
  if (manual) stepOnce();
  else
    for (int i = 0; i < 200 && taskAlive; i++) plat::delayMs(5);   // the task closes the file
}

void status(Status &out) {
  plat::lock();
  out = pub;
  plat::unlock();
}

void history(uint8_t *out, int n) {
  int end = histPos;
  for (int i = 0; i < n; i++) {
    int k = end - n + i;
    out[i] = k < 0 ? 0 : hist[k & 255];
  }
}

void setVoxThreshold(int level) { voxThr = level < 1 ? 1 : level > 100 ? 100 : level; }

void pump(int steps) {
  for (int i = 0; i < steps && manual; i++) stepOnce();
}

}  // namespace recorder
