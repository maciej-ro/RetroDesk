// RetroDesk – music player engine (see player.h).
//
// One background task does everything: reads the file or the network stream into a buffer, finds
// MP3 frames, decodes them with Helix and queues the PCM for the audio driver (snd::streamWrite
// blocks while the driver's buffer is full, which paces the decoder). The task starts with the
// first song and ends a few seconds after playback stops, so its memory (decoder ~25 KB, buffer,
// TLS session) is only taken while music plays. The apps talk to it through a one-slot command box
// and read a copy of the state (Info) – both under plat::lock().
#include "player.h"
#include "sound.h"
#include "adpcm.h"
#include "../system/platform.h"
#include "../gfx/display.h"
#include "../system/netio.h"
#include "../../third_party/helix_mp3/mp3dec.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace player {

// ---- commands from the apps ----------------------------------------------------------------------
enum CmdType : uint8_t { C_NONE, C_FILE, C_URL, C_STOP, C_PAUSE, C_SEEK };
static volatile CmdType cmdType = C_NONE;
static char cmdArg[200], cmdName[64];
static float cmdSeek = 0;
static volatile bool taskRunning = false, manual = false;

// ---- what the apps see -----------------------------------------------------------------------------
static Info pub;
static volatile uint32_t chg = 1;
static volatile int peakL = 0, peakR = 0;
static volatile bool endedFlag = false;

// ---- engine state (only touched by the task) -------------------------------------------------------
static State st = IDLE;
static Kind kind_ = NONE;
static HMP3Decoder dec = nullptr;
static uint8_t *buf = nullptr;
static int cap = 0, rd = 0, wr = 0;
static int16_t *pcm = nullptr;
static FILE *fp = nullptr;
static netio::Conn *conn = nullptr;
static bool srcEnd = false, draining = false, firstFrame = true;
static long audioStart = 0, audioLen = 0;
static uint32_t xingFrames = 0;
static uint8_t toc[100];
static bool hasToc = false;
static uint64_t framesOut = 0;
static int rate = 0, chans = 0, kbps = 0, badFrames = 0, reconnects = 0;
static int metaint = 0, metaLeft = 0;
// WAV files (the recorder's): 1 = PCM 16-bit, 0x11 = IMA ADPCM, 0 = not a WAV (MP3)
static int wavFmt = 0, wavCh = 1, wavRate = 0, wavBlock = 0, wavSpb = 0;
static uint32_t lastData = 0, lastPublish = 0;
// radio statistics (Serial log every 5 s, and shown in the Radio window)
static uint32_t statT0 = 0, statBytes = 0, statFrames = 0, statDecMs = 0, underruns = 0;
static int inKbps = 0;
static int refillPct = 40;   // start after 40 % of the buffer; after each drop-out wait for more
static char title[96], artist[64], album[64], station[64], source[200], error[64];

static const int MIN_FRAME_BYTES = 1800;   // more than the largest MP3 frame (1441 bytes)

// ---- text helpers ----------------------------------------------------------------------------------
static void copyStr(char *d, int n, const char *s) {
  snprintf(d, n, "%s", s ? s : "");
}
static void putUtf8(char *&o, char *end, uint32_t cp) {
  if (cp < 0x80) {
    if (o < end) *o++ = (char)cp;
  } else if (cp < 0x800) {
    if (o + 1 < end) *o++ = (char)(0xC0 | cp >> 6), *o++ = (char)(0x80 | (cp & 0x3F));
  } else if (o + 2 < end)
    *o++ = (char)(0xE0 | cp >> 12), *o++ = (char)(0x80 | ((cp >> 6) & 0x3F)), *o++ = (char)(0x80 | (cp & 0x3F));
}
static bool validUtf8(const char *s) {
  const uint8_t *p = (const uint8_t *)s;
  while (*p) {
    int n = *p < 0x80 ? 0 : (*p & 0xE0) == 0xC0 ? 1 : (*p & 0xF0) == 0xE0 ? 2 : (*p & 0xF8) == 0xF0 ? 3 : -1;
    if (n < 0) return false;
    p++;
    while (n--) {
      if ((*p & 0xC0) != 0x80) return false;
      p++;
    }
  }
  return true;
}
// Stream titles are usually UTF-8; some stations send Latin-1. Turn anything invalid into UTF-8.
static void fixText(char *s, int n) {
  if (validUtf8(s)) return;
  char tmp[160];
  char *o = tmp, *end = tmp + sizeof(tmp) - 1;
  for (const uint8_t *p = (const uint8_t *)s; *p; p++) putUtf8(o, end, *p);
  *o = 0;
  copyStr(s, n, tmp);
}
// ID3 text frame -> UTF-8 (encoding byte first: 0 Latin-1, 1 UTF-16 + BOM, 2 UTF-16BE, 3 UTF-8)
static void id3Text(const uint8_t *d, int len, char *out, int n) {
  out[0] = 0;
  if (len < 2) return;
  int enc = d[0];
  d++, len--;
  char *o = out, *end = out + n - 1;
  if (enc == 1 || enc == 2) {
    bool le = false;
    if (enc == 1 && len >= 2) {
      le = d[0] == 0xFF && d[1] == 0xFE;
      if ((d[0] == 0xFF && d[1] == 0xFE) || (d[0] == 0xFE && d[1] == 0xFF)) d += 2, len -= 2;
    }
    for (int i = 0; i + 1 < len; i += 2) {
      uint32_t cp = le ? (d[i] | d[i + 1] << 8) : (d[i] << 8 | d[i + 1]);
      if (!cp) break;
      if (cp >= 0xD800 && cp < 0xE000) cp = '?';
      putUtf8(o, end, cp);
    }
  } else
    for (int i = 0; i < len && d[i]; i++) {
      if (enc == 3) {
        if (o < end) *o++ = (char)d[i];
      } else
        putUtf8(o, end, d[i]);
    }
  *o = 0;
  while (o > out && o[-1] == ' ') *--o = 0;
}

bool parseStreamTitle(const char *meta, char *out, int n) {
  const char *p = strstr(meta, "StreamTitle='");
  if (!p) return false;
  p += 13;
  const char *e = strstr(p, "';");
  if (!e) e = p + strlen(p);
  int len = (int)(e - p);
  if (len >= n) len = n - 1;
  memcpy(out, p, len);
  out[len] = 0;
  fixText(out, n);
  return true;
}

// ---- publishing ------------------------------------------------------------------------------------
static void publish(bool changed) {
  Info i;
  i.state = st;
  i.kind = kind_;
  copyStr(i.title, sizeof(i.title), title);
  copyStr(i.artist, sizeof(i.artist), artist);
  copyStr(i.album, sizeof(i.album), album);
  copyStr(i.station, sizeof(i.station), station);
  copyStr(i.source, sizeof(i.source), source);
  copyStr(i.error, sizeof(i.error), error);
  int queued = snd::streamQueued();
  uint64_t played = framesOut > (uint64_t)queued ? framesOut - queued : 0;
  i.posMs = rate ? (uint32_t)(played * 1000 / rate) : 0;
  i.durMs = 0;
  if (kind_ == LOCAL && wavFmt && wavRate) {
    uint64_t total = wavFmt == 1 ? (uint64_t)audioLen / (wavCh * 2) : (uint64_t)audioLen / wavBlock * wavSpb;
    i.durMs = (uint32_t)(total * 1000 / wavRate);
  } else if (kind_ == LOCAL) {
    if (xingFrames && rate) i.durMs = (uint32_t)((uint64_t)xingFrames * (rate >= 32000 ? 1152 : 576) * 1000 / rate);
    else if (kbps) i.durMs = (uint32_t)((uint64_t)audioLen * 8 / kbps);
  }
  i.bitrate = kbps;
  i.sampleRate = rate;
  i.channels = chans;
  i.bufferPct = cap ? (wr - rd) * 100 / cap : 0;
  i.refillPct = refillPct;
  i.bufferKB = cap / 1024;
  i.netKbps = inKbps;
  i.dropouts = underruns;
  plat::lock();
  pub = i;
  if (changed) chg = chg + 1;
  plat::unlock();
  lastPublish = plat::millis();
}

// ---- opening and closing ---------------------------------------------------------------------------
static void closeAll() {
  if (fp) {
    display::BusGuard bus;   // the SD card shares the display's bus on the C6
    fclose(fp);
  }
  fp = nullptr;
  if (conn) netio::close(conn);
  conn = nullptr;
  snd::streamClose();
  if (dec) MP3FreeDecoder(dec);
  dec = nullptr;
  free(buf);
  buf = nullptr;
  free(pcm);
  pcm = nullptr;
  cap = rd = wr = 0;
}

static void resetCounters() {
  framesOut = 0;
  rate = chans = kbps = badFrames = 0;
  srcEnd = draining = false;
  firstFrame = true;
  xingFrames = 0;
  hasToc = false;
  audioStart = audioLen = 0;
  metaint = metaLeft = 0;
  wavFmt = 0;
  statT0 = statBytes = statFrames = statDecMs = underruns = 0;
  inKbps = 0;
  refillPct = 40;
}

static void fail(const char *msg) {
  closeAll();
  copyStr(error, sizeof(error), msg);
  st = FAILED;
  plat::log("[player] %s", msg);
  publish(true);
}

static bool allocCommon(int bufBytes) {
  if (!dec) dec = MP3InitDecoder();
  if (!pcm) pcm = (int16_t *)malloc(2 * 1152 * sizeof(int16_t));
  // leave ~24 KB for Wi-Fi / TLS and the desktop
  for (int b = bufBytes; b >= 8192 && !buf; b -= 8192)
    if (b == 8192 || (size_t)b + 24576 <= plat::bigAllocMax()) buf = (uint8_t *)malloc(b), cap = buf ? b : 0;
  if (buf) plat::log("[player] buffer %d KB", cap / 1024);
  if (!dec || !pcm || !buf) {
    fail("Not enough memory to play");
    return false;
  }
  rd = wr = 0;
  return true;
}

static uint32_t syncsafe(const uint8_t *p) { return (p[0] & 0x7F) << 21 | (p[1] & 0x7F) << 14 | (p[2] & 0x7F) << 7 | (p[3] & 0x7F); }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

// ID3v2 at the start (title, artist, album; pictures are skipped) and ID3v1 at the end
static void readTags(long fileSize) {
  uint8_t h[10];
  audioStart = 0;
  fseek(fp, 0, SEEK_SET);
  if (fread(h, 1, 10, fp) == 10 && !memcmp(h, "ID3", 3)) {
    int ver = h[3];
    uint32_t size = syncsafe(h + 6);
    audioStart = 10 + size + ((h[5] & 0x10) ? 10 : 0);
    long pos = 10, end = 10 + size;
    if (h[5] & 0x40) {   // extended header
      uint8_t x[4];
      if (fread(x, 1, 4, fp) == 4) pos += ver >= 4 ? syncsafe(x) : be32(x) + 4;
    }
    int hdr = ver == 2 ? 6 : 10;
    for (int guard = 0; guard < 64 && pos + hdr <= end; guard++) {
      fseek(fp, pos, SEEK_SET);
      uint8_t f[10];
      if (fread(f, 1, hdr, fp) != (size_t)hdr || f[0] == 0) break;
      uint32_t fs = ver == 2 ? (f[3] << 16 | f[4] << 8 | f[5]) : ver >= 4 ? syncsafe(f + 4) : be32(f + 4);
      char id[5] = {0};
      memcpy(id, f, ver == 2 ? 3 : 4);
      char *dst = nullptr;
      int dn = 0;
      if (!strcmp(id, "TIT2") || !strcmp(id, "TT2")) dst = title, dn = sizeof(title);
      else if (!strcmp(id, "TPE1") || !strcmp(id, "TP1")) dst = artist, dn = sizeof(artist);
      else if (!strcmp(id, "TALB") || !strcmp(id, "TAL")) dst = album, dn = sizeof(album);
      if (dst && fs > 1 && fs < 400) {
        uint8_t d[400];
        if (fread(d, 1, fs, fp) == fs) id3Text(d, fs, dst, dn);
      }
      pos += hdr + fs;
    }
  }
  audioLen = fileSize - audioStart;
  if (fileSize >= 128 + audioStart) {
    uint8_t t[128];
    fseek(fp, fileSize - 128, SEEK_SET);
    if (fread(t, 1, 128, fp) == 128 && !memcmp(t, "TAG", 3)) {
      audioLen -= 128;
      uint8_t field[31];
      auto v1 = [&](int off, char *dst, int dn) {
        if (dst[0]) return;
        field[0] = 0;   // as Latin-1 "frame": encoding byte 0
        memcpy(field + 1, t + off, 30);
        id3Text(field, 31, dst, dn);
      };
      v1(3, title, sizeof(title));
      v1(33, artist, sizeof(artist));
      v1(63, album, sizeof(album));
    }
  }
  if (audioLen < 0) audioLen = 0;
}

// RIFF/WAVE: find "fmt " and "data". Returns false for a WAV this player cannot play;
// true for a playable WAV (wavFmt set) or a file that is not a WAV at all.
static bool readWav(long fileSize) {
  uint8_t h[12];
  fseek(fp, 0, SEEK_SET);
  if (fread(h, 1, 12, fp) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return true;
  long pos = 12;
  bool haveFmt = false;
  while (pos + 8 <= fileSize) {
    uint8_t c[8];
    fseek(fp, pos, SEEK_SET);
    if (fread(c, 1, 8, fp) != 8) break;
    uint32_t len = c[4] | c[5] << 8 | c[6] << 16 | (uint32_t)c[7] << 24;
    if (!memcmp(c, "fmt ", 4) && len >= 16) {
      uint8_t f[20] = {0};
      if (fread(f, 1, len < 20 ? len : 20, fp) < 16) break;
      int tag = f[0] | f[1] << 8, bits = f[14] | f[15] << 8;
      wavCh = f[2] | f[3] << 8;
      wavRate = f[4] | f[5] << 8 | f[6] << 16;
      wavBlock = f[12] | f[13] << 8;
      wavSpb = len >= 20 ? (f[18] | f[19] << 8) : 0;
      if (tag == 1 && bits == 16 && (wavCh == 1 || wavCh == 2)) wavFmt = 1;
      else if (tag == 0x11 && wavCh == 1 && wavBlock >= 8 && wavBlock <= 1024) {
        wavFmt = 0x11;
        if (!wavSpb) wavSpb = (wavBlock - 4) * 2 + 1;
      } else {
        copyStr(error, sizeof(error), "Only 16-bit PCM and IMA ADPCM (mono) WAV files play");
        return false;
      }
      haveFmt = true;
    } else if (!memcmp(c, "data", 4) && haveFmt) {
      audioStart = pos + 8;
      audioLen = len;
      if (audioStart + audioLen > fileSize) audioLen = fileSize - audioStart;   // still being written
      if (wavRate < 8000 || wavRate > 48000) {
        copyStr(error, sizeof(error), "Unsupported WAV sample rate");
        return false;
      }
      return true;
    }
    pos += 8 + len + (len & 1);
  }
  copyStr(error, sizeof(error), "Damaged WAV file");
  return false;
}

static void openFile(const char *path) {
  closeAll();
  display::BusGuard bus;
  resetCounters();
  kind_ = LOCAL;
  title[0] = artist[0] = album[0] = station[0] = error[0] = 0;
  copyStr(source, sizeof(source), path);
  fp = fopen(path, "rb");
  if (!fp) return fail("Cannot open the file");
  fseek(fp, 0, SEEK_END);
  long size = ftell(fp);
  if (!readWav(size)) {
    fail(error[0] ? error : "Unsupported WAV file");
    return;
  }
  if (!wavFmt) readTags(size);
  if (!title[0]) {   // file name without folder and extension
    const char *b = strrchr(path, '/');
    copyStr(title, sizeof(title), b ? b + 1 : path);
    if (char *dot = strrchr(title, '.')) *dot = 0;
  }
  fseek(fp, audioStart, SEEK_SET);
  if (!allocCommon(8192)) return;
  st = PLAYING;
  publish(true);
}

static bool connectStream() {
  netio::Info ni;
  conn = netio::open(source, ni, true);
  if (!conn) {
    fail(ni.error[0] ? ni.error : "Cannot connect");
    return false;
  }
  const char *ct = ni.contentType;
  if (strcasestr(ct, "aac") || strcasestr(ct, "ogg") || strcasestr(ct, "flac") || strcasestr(ct, "opus")) {
    fail("Not MP3 (AAC/Ogg): try another stream");
    return false;
  }
  if (strcasestr(ct, "text/html")) {
    fail("That address is a web page, not a stream");
    return false;
  }
  metaint = ni.metaint;
  metaLeft = metaint;
  if (!station[0]) copyStr(station, sizeof(station), ni.name[0] ? ni.name : "Internet radio");
  fixText(station, sizeof(station));
  if (ni.bitrate) kbps = ni.bitrate;
  srcEnd = false;
  lastData = plat::millis();
  return true;
}

static void openUrl(const char *url, const char *name) {
  closeAll();
  resetCounters();
  kind_ = RADIO;
  title[0] = artist[0] = album[0] = error[0] = 0;
  copyStr(station, sizeof(station), name);
  copyStr(source, sizeof(source), url);
  st = CONNECTING;
  publish(true);
  reconnects = 0;
  if (!connectStream()) return;
  if (!allocCommon(49152)) return;   // up to 3 s at 128 kbit/s
  st = BUFFERING;
  publish(true);
}

// ---- reading ----------------------------------------------------------------------------------------
static int readFull(uint8_t *p, int n, int timeoutMs) {
  int got = 0;
  uint32_t t0 = plat::millis();
  while (got < n && (int)(plat::millis() - t0) < timeoutMs) {
    int r = netio::read(conn, p + got, n - got, 200);
    if (r < 0) return -1;
    got += r;
  }
  return got;
}

// Network bytes -> buffer, with the ICY metadata blocks taken out
static void readNet() {
  for (int loops = 0; loops < 16; loops++) {
    int room = cap - wr;
    if (room < 512 || srcEnd) return;
    if (metaint && metaLeft == 0) {
      uint8_t lenByte;
      int r = readFull(&lenByte, 1, 3000);
      if (r != 1) {
        if (r < 0) srcEnd = true;
        return;
      }
      int ml = lenByte * 16;
      if (ml) {
        char meta[4081];
        if (readFull((uint8_t *)meta, ml, 4000) != ml) {
          srcEnd = true;
          return;
        }
        meta[ml] = 0;
        char t[96];
        if (parseStreamTitle(meta, t, sizeof(t)) && strcmp(t, title)) {
          copyStr(title, sizeof(title), t);
          publish(true);
        }
      }
      metaLeft = metaint;
    }
    int want = room;
    if (metaint && want > metaLeft) want = metaLeft;
    int n = netio::read(conn, buf + wr, want, 0);
    if (n < 0) {
      srcEnd = true;
      return;
    }
    if (n == 0) return;
    wr += n;
    statBytes += n;
    if (metaint) metaLeft -= n;
    lastData = plat::millis();
  }
}

static void fill() {
  if (!buf) return;
  if (rd > 0 && (rd >= cap / 2 || cap - wr < 2048)) {   // keep the unread part at the start
    memmove(buf, buf + rd, wr - rd);
    wr -= rd;
    rd = 0;
  }
  if (kind_ == LOCAL) {
    if (!srcEnd && cap - wr >= 1024) {
      long left = audioStart + audioLen - ftell(fp);   // do not feed the ID3v1 tag to the decoder
      int want = cap - wr;
      if (left < want) want = left > 0 ? (int)left : 0;
      int n = 0;
      if (want) {
        display::BusGuard bus;
        n = (int)fread(buf + wr, 1, want, fp);
      }
      if (n <= 0) srcEnd = true;
      else wr += n;
    }
  } else
    readNet();
}

// Xing / Info header of a VBR file: number of frames (-> duration) and a seek table
static void parseXing(const uint8_t *p, int n) {
  if (n < 160) return;
  int ver = (p[1] >> 3) & 3, mono = ((p[3] >> 6) & 3) == 3;
  int off = ver == 3 ? (mono ? 21 : 36) : (mono ? 13 : 21);
  if (memcmp(p + off, "Xing", 4) && memcmp(p + off, "Info", 4)) return;
  uint32_t flags = be32(p + off + 4);
  const uint8_t *q = p + off + 8;
  if (flags & 1) xingFrames = be32(q), q += 4;
  if (flags & 2) q += 4;
  if (flags & 4) memcpy(toc, q, 100), hasToc = true;
}

static void finishFile() {
  draining = true;   // wait until the driver has played what is queued
}

static void reconnect() {
  if (conn) netio::close(conn);
  conn = nullptr;
  if (++reconnects > 5) return fail("The station stopped sending");
  plat::log("[player] reconnecting (%d)", reconnects);
  st = CONNECTING;
  publish(true);
  rd = wr = 0;
  if (!connectStream()) return;
  st = BUFFERING;
  publish(true);
}

static bool output(int frames, int nChans, int srate, int frameKbps);

// One piece of a WAV file: up to 1152 PCM frames or one ADPCM block
static bool wavStep() {
  int avail = wr - rd;
  int frameBytes = wavFmt == 1 ? wavCh * 2 : wavBlock;
  int want = wavFmt == 1 ? 1152 * frameBytes : wavBlock;
  if (avail < want && !srcEnd) return false;
  if (avail < frameBytes) {
    finishFile();
    return false;
  }
  int frames;
  if (wavFmt == 1) {
    int nb = (avail < want ? avail : want) / frameBytes * frameBytes;
    memcpy(pcm, buf + rd, nb);   // the buffer may not be 2-byte aligned
    rd += nb;
    frames = nb / frameBytes;
  } else {
    frames = adpcm::decodeBlock(buf + rd, wavBlock, pcm);
    rd += wavBlock;
  }
  int k = wavFmt == 1 ? wavRate * wavCh * 16 / 1000 : wavRate * wavBlock * 8 / wavSpb / 1000;
  return output(frames, wavCh, wavRate, k);
}

// Decode one frame. Returns true if it did something.
static bool decodeStep() {
  if (wavFmt) return wavStep();
  int avail = wr - rd;
  if (kind_ == RADIO) {
    if (st == BUFFERING) {
      if (avail >= cap * refillPct / 100 || (srcEnd && avail > 0)) {
        st = PLAYING;
        publish(true);
      } else {
        if (srcEnd || plat::millis() - lastData > 15000) reconnect();
        return false;
      }
    }
    if (avail < MIN_FRAME_BYTES && !srcEnd) {   // the network fell behind: buffer again
      underruns++;
      if (refillPct < 90) refillPct += 25;   // a longer cushion next time
      plat::log("[player] buffer empty (%u), refilling to %d%% of %d KB, network %d kbit/s", (unsigned)underruns, refillPct, cap / 1024, inKbps);
      st = BUFFERING;
      publish(true);
      return false;
    }
    if (srcEnd && avail < MIN_FRAME_BYTES) {
      reconnect();
      return false;
    }
  } else if (avail < MIN_FRAME_BYTES && !srcEnd)
    return false;
  if (avail <= 0) {
    if (srcEnd) finishFile();
    return false;
  }
  int off = MP3FindSyncWord(buf + rd, avail);
  if (off < 0) {
    rd = wr - 3 > rd ? wr - 3 : rd;
    if (srcEnd) finishFile();
    return false;
  }
  rd += off;
  avail -= off;
  if (firstFrame && kind_ == LOCAL) parseXing(buf + rd, avail);
  unsigned char *p = buf + rd;
  int left = avail;
  uint32_t td = plat::millis();
  int err = MP3Decode(dec, &p, &left, pcm, 0);
  statDecMs += plat::millis() - td;
  statFrames++;
  if (err == ERR_MP3_INDATA_UNDERFLOW) {
    if (srcEnd) finishFile();
    else if (avail >= 4096) rd++;
    return false;
  }
  if (err == ERR_MP3_MAINDATA_UNDERFLOW) {   // bit reservoir not filled yet (after a start or seek)
    rd = p - buf;
    return true;
  }
  if (err) {
    rd++;
    if (++badFrames > 400) fail(kind_ == RADIO ? "This stream is not MP3" : "This file is not a valid MP3");
    return true;
  }
  rd = p - buf;
  badFrames = 0;
  MP3FrameInfo fi;
  MP3GetLastFrameInfo(dec, &fi);
  if (fi.nChans < 1 || fi.outputSamps <= 0) return true;
  return output(fi.outputSamps / fi.nChans, fi.nChans, fi.samprate, fi.bitrate / 1000);
}

// Decoded PCM in pcm[] -> the speaker (shared by MP3 and WAV)
static bool output(int frames, int nChans, int srate, int frameKbps) {
  if (!snd::streaming() || snd::streamRate() != srate) {
    if (!snd::streamOpen(srate)) {
      fail(snd::available() ? "The microphone is in use: close Tuner / Noise Meter" : "This board has no speaker");
      return false;
    }
  }
  bool infoChanged = firstFrame || rate != srate;
  rate = srate;
  chans = nChans;
  if (kind_ == LOCAL) {
    if (wavFmt)
      kbps = frameKbps;
    else if (xingFrames)   // VBR: the average over the whole file
      kbps = (int)((uint64_t)audioLen * 8 * rate / ((uint64_t)xingFrames * (rate >= 32000 ? 1152 : 576) * 1000));
    else if (firstFrame)
      kbps = frameKbps;
  } else if (!kbps)
    kbps = frameKbps;   // radio: icy-br if the server sent it
  firstFrame = false;
  int pl = 0, pr = 0;
  for (int i = 0; i < frames; i++) {
    int a = pcm[i * chans], b = chans == 2 ? pcm[i * chans + 1] : a;
    if (a < 0) a = -a;
    if (b < 0) b = -b;
    if (a > pl) pl = a;
    if (b > pr) pr = b;
  }
  if (pl > peakL) peakL = pl;
  if (pr > peakR) peakR = pr;
  int done = 0, tries = 0;
  while (done < frames) {
    done += snd::streamWrite(pcm + done * chans, frames - done, chans, 40);
    if (cmdType != C_NONE || ++tries > (manual ? 1 : 200)) break;   // stay responsive to stop / seek
    if (kind_ == RADIO) readNet();
  }
  framesOut += frames;
  uint32_t nowS = plat::millis();
  if (nowS - statT0 >= 5000) {
    if (statT0) {
      inKbps = (int)((uint64_t)statBytes * 8 / (nowS - statT0));
      if (kind_ == RADIO)
        plat::log("[player] network %d kbit/s (stream %d), buffer %d%% of %d KB, decode %u ms/frame, drop-outs %u", inKbps, kbps, (wr - rd) * 100 / cap,
                  cap / 1024, statFrames ? (unsigned)(statDecMs / statFrames) : 0, (unsigned)underruns);
    }
    statT0 = nowS;
    statBytes = statFrames = statDecMs = 0;
  }
  if (infoChanged || plat::millis() - lastPublish > 250) publish(infoChanged);
  return true;
}

static void doSeek(float f) {
  if (kind_ != LOCAL || !fp || st == FAILED) return;
  if (f < 0) f = 0;
  if (f > 0.999f) f = 0.999f;
  long off;
  if (hasToc) {
    int i = (int)(f * 100);
    float a = toc[i], b = i < 99 ? toc[i + 1] : 256;
    off = (long)((a + (b - a) * (f * 100 - i)) / 256.0f * audioLen);
  } else
    off = (long)(f * audioLen);
  if (wavFmt) {   // whole frames / blocks
    int unit = wavFmt == 1 ? wavCh * 2 : wavBlock;
    off -= off % unit;
  }
  {
    display::BusGuard bus;
    fseek(fp, audioStart + off, SEEK_SET);
  }
  rd = wr = 0;
  srcEnd = draining = false;
  snd::streamFlush();
  uint32_t dur = pub.durMs;
  framesOut = (uint64_t)(f * dur) * rate / 1000;
  if (st == ENDED) st = PLAYING;
  publish(true);
}

// ---- the task ---------------------------------------------------------------------------------------
static bool takeCmd(CmdType &t, char *arg, char *name, float &f) {
  plat::lock();
  t = cmdType;
  if (t != C_NONE) {
    memcpy(arg, cmdArg, sizeof(cmdArg));
    memcpy(name, cmdName, sizeof(cmdName));
    f = cmdSeek;
    cmdType = C_NONE;
  }
  plat::unlock();
  return t != C_NONE;
}

static bool step() {
  CmdType t;
  char arg[200], name[64];
  float f;
  if (takeCmd(t, arg, name, f)) {
    switch (t) {
      case C_FILE: openFile(arg); break;
      case C_URL: openUrl(arg, name); break;
      case C_STOP:
        closeAll();
        st = IDLE;
        kind_ = NONE;
        error[0] = 0;
        publish(true);
        break;
      case C_PAUSE:
        if (st == PAUSED) {
          if (kind_ == RADIO) openUrl(source, station);
          else st = PLAYING;
        } else if (st == PLAYING || st == BUFFERING || st == CONNECTING) {
          if (kind_ == RADIO) {   // a live stream cannot wait: hang up, reconnect on resume
            if (conn) netio::close(conn);
            conn = nullptr;
            snd::streamClose();
          } else
            snd::streamFlush();
          st = PAUSED;
        } else if (st == ENDED && kind_ == LOCAL)
          openFile(source);
        publish(true);
        break;
      case C_SEEK: doSeek(f); break;
      default: break;
    }
    return true;
  }
  if (draining) {
    if (snd::streamQueued() == 0) {
      closeAll();
      draining = false;
      st = ENDED;
      endedFlag = true;
      publish(true);
    }
    return false;
  }
  if (st == PLAYING || st == BUFFERING) {
    fill();
    bool did = decodeStep();
    if (!did && plat::millis() - lastPublish > 250) publish(false);
    return did;
  }
  return false;
}

static void taskFn(void *) {
  uint32_t idleSince = plat::millis();
  for (;;) {
    bool did = step();
    bool idle = st == IDLE || st == ENDED || st == FAILED;
    if (idle) {
      if (plat::millis() - idleSince > 4000) {
        plat::lock();
        bool pending = cmdType != C_NONE;
        if (!pending) taskRunning = false;
        plat::unlock();
        if (!pending) return;   // the task ends; everything was freed by closeAll()
      }
      plat::delayMs(20);
    } else {
      idleSince = plat::millis();
      if (!did) plat::delayMs(st == PAUSED ? 20 : 4);
    }
  }
}

static void post(CmdType t, const char *arg, const char *name, float f) {
  plat::lock();
  cmdType = t;
  copyStr(cmdArg, sizeof(cmdArg), arg);
  copyStr(cmdName, sizeof(cmdName), name);
  cmdSeek = f;
  bool start = !taskRunning && !manual;
  if (start) taskRunning = true;
  plat::unlock();
  if (start && !plat::startTask(taskFn, nullptr, 14336, 4, "player")) {
    plat::lock();
    taskRunning = false;
    manual = true;   // simulator: sim_main calls pump()
    plat::unlock();
  }
}

bool playFile(const char *path) {
  if (!snd::available()) return false;
  post(C_FILE, path, "", 0);
  return true;
}
bool playUrl(const char *url, const char *name) {
  if (!snd::available()) return false;
  post(C_URL, url, name, 0);
  return true;
}
void stop() {
  if (taskRunning || manual) post(C_STOP, "", "", 0);
}
void togglePause() { post(C_PAUSE, "", "", 0); }
void seek(float f) { post(C_SEEK, "", "", f); }

void info(Info &out) {
  plat::lock();
  out = pub;
  plat::unlock();
}
State state() { return pub.state; }
Kind kind() { return pub.kind; }
uint32_t changes() { return chg; }
void levels(int &l, int &r) {
  l = peakL * 100 / 32768;
  r = peakR * 100 / 32768;
  peakL = 0;
  peakR = 0;
}
bool takeEnded() {
  if (!endedFlag) return false;
  endedFlag = false;
  return true;
}

void pump(int steps, bool drainOut) {
  static int16_t drain[160 * 2];
  for (int i = 0; i < steps; i++) {
    if (drainOut && snd::streaming())   // the simulator has no audio task: consume like the driver would
      for (int k = 0; k < 8; k++) snd::renderOut(drain, 160, snd::outputRate());
    step();
  }
}

}  // namespace player
