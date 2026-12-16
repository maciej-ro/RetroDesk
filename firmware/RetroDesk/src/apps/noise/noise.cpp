// RetroDesk – Noise Meter: sound level from the microphone with a 2-minute history and an alarm
// when it gets too loud. The level is an estimate in dB: the microphone is not calibrated, so
// "Calibrate" lets you add an offset (e.g. to match a phone sound meter app).
#include "../../core/window/app.h"
#include "../../core/audio/sound.h"
#include "../../core/system/platform.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

using theme::cur;

class NoiseApp : public App {
  static const int HIST = 240;   // one value every 0.5 s = 2 minutes
  uint8_t hist[HIST];
  int histLen = 0;
  float db = 0, shown = 0, peak = 0, winMax = 0;
  int64_t acc = 0;
  int accN = 0;
  uint32_t lastHist = 0, lastAlarm = 0, lastDraw = 0;
  int offset = 100, limit = 75;
  bool micOk = false, alarmOn = true;
  int down = -1;
  enum { B_LIMDN, B_LIMUP, B_ALARM, B_CALDN, B_CALUP, B_RESET, B_COUNT };

  Rect btn(int i) const {
    int y = clientH() - 44, W = clientW();
    switch (i) {
      case B_LIMDN: return Rect(8, y, 36, 36);
      case B_LIMUP: return Rect(48, y, 36, 36);
      case B_ALARM: return Rect(88, y, 110, 36);
      case B_CALDN: return Rect(W - 172, y, 36, 36);
      case B_CALUP: return Rect(W - 132, y, 36, 36);
      default: return Rect(W - 92, y, 84, 36);
    }
  }
  static uint16_t colorFor(float v) { return v < 60 ? hex565(0x3CB043) : v < 80 ? hex565(0xF5D33B) : hex565(0xE0383C); }

 public:
  void onOpen() override {
    offset = plat::getInt("noiseOff", 100);
    limit = plat::getInt("noiseLim", 75);
    micOk = snd::micStart();
  }
  bool onClose() override {
    snd::micStop();
    return true;
  }
  uint16_t tickInterval() override { return 20; }
  void onTick(uint32_t now) override {
    if (!micOk) return;
    int16_t buf[512];
    int n = snd::micRead(buf, 512, 0);
    for (int i = 0; i < n; i++) acc += (int32_t)buf[i] * buf[i];
    accN += n;
    if (accN >= 1600) {   // every 0.1 s
      float rms = sqrtf((float)(acc / accN));
      acc = 0;
      accN = 0;
      db = rms < 1 ? 0 : 20 * log10f(rms / 32768.0f) + offset;
      if (db < 0) db = 0;
      if (db > peak) peak = db;
      if (db > winMax) winMax = db;
      if (alarmOn && db > limit && now - lastAlarm > 3000) {
        lastAlarm = now;
        snd::micStop();   // do not measure our own beep
        snd::play(snd::S_ERROR);
        micOk = snd::micStart();
      }
    }
    if (now - lastHist >= 500) {
      lastHist = now;
      if (histLen == HIST) memmove(hist, hist + 1, HIST - 1), histLen--;
      hist[histLen++] = (uint8_t)(winMax > 120 ? 120 : winMax);
      winMax = 0;
    }
    if (now - lastDraw >= 100) {
      lastDraw = now;
      shown += (db - shown) * 0.5f;
      invalidate(Rect(0, 0, clientW(), clientH() - 50));
    }
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    int W = clientW();
    Rect a(4, 4, W - 8, clientH() - 56);
    c.fillRect(a, hex565(0x101418));
    if (!micOk) {
      c.textAligned(a, "No microphone found on this board.", font_ui, 0xFFFF);
    } else {
      char t[24];
      snprintf(t, sizeof(t), "%d dB", (int)lroundf(shown));
      uint16_t col = colorFor(shown);
      bool loud = alarmOn && shown > limit;
      if (loud) c.fillRect(a.x, a.y, a.w, 70, hex565(0x501010));
      c.textAligned(Rect(a.x, a.y + 6, a.w, 60), t, font_big, col);
      // bar 30..110 dB
      Rect bar(a.x + 16, a.y + 76, a.w - 32, 18);
      c.fillRect(bar, hex565(0x283038));
      int fill = (int)((shown - 30) * bar.w / 80);
      fill = fill < 0 ? 0 : fill > bar.w ? bar.w : fill;
      c.fillRect(bar.x, bar.y, fill, bar.h, col);
      int lx = bar.x + (limit - 30) * bar.w / 80;
      if (alarmOn) c.fillRect(lx - 1, bar.y - 4, 3, bar.h + 8, 0xFFFF);
      // history graph
      Rect g(a.x + 16, a.y + 108, a.w - 32, a.h - 150);
      c.rect(g.x - 1, g.y - 1, g.w + 2, g.h + 2, hex565(0x404850));
      for (int v = 40; v <= 100; v += 20) {
        int y = g.bottom() - (v - 30) * g.h / 80;
        c.hline(g.x, y, g.w, hex565(0x20282E));
        char l[8];
        snprintf(l, sizeof(l), "%d", v);
        c.text(g.x + 2, y - 16, l, font_ui, hex565(0x606870));
      }
      for (int i = 0; i < histLen; i++) {
        int x = g.x + i * g.w / HIST, w = g.w / HIST + 1;
        int v = hist[i], h = (v - 30) * g.h / 80;
        if (h > 0) c.fillRect(x, g.bottom() - (h > g.h ? g.h : h), w, h > g.h ? g.h : h, colorFor(v));
      }
      snprintf(t, sizeof(t), "Peak %d dB", (int)lroundf(peak));
      c.text(a.x + 16, a.bottom() - 34, t, font_ui, 0xFFFF);
      c.textAligned(Rect(a.x, a.bottom() - 34, a.w - 16, 24), "last 2 minutes, approx. dB", font_ui, hex565(0x808890), ALIGN_RIGHT);
    }
    char l[24];
    for (int i = 0; i < B_COUNT; i++) {
      const char *lbl = i == B_LIMDN || i == B_CALDN ? "–" : i == B_LIMUP || i == B_CALUP ? "+" : i == B_RESET ? "Reset" : nullptr;
      if (i == B_ALARM) snprintf(l, sizeof(l), alarmOn ? "Alarm %d" : "Alarm off", limit), lbl = l;
      ui::button(c, btn(i), lbl, down == i || (i == B_ALARM && alarmOn), micOk);
    }
    snprintf(l, sizeof(l), "Cal %+d", offset - 100);
    c.textAligned(Rect(btn(B_ALARM).right() + 4, btn(B_ALARM).y, btn(B_CALDN).x - btn(B_ALARM).right() - 8, 36), l, font_ui, cur.text, ALIGN_RIGHT);
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    int hit = -1;
    for (int i = 0; i < B_COUNT; i++)
      if (btn(i).contains(x, y)) hit = i;
    if (e.type == EV_DOWN && e.button == BTN_LEFT && hit >= 0) {
      down = hit;
      invalidate();
    } else if (e.type == EV_UP && down >= 0) {
      int d = down;
      down = -1;
      if (d == hit) {
        if (d == B_LIMDN || d == B_LIMUP) limit += d == B_LIMUP ? 5 : -5, limit = limit < 40 ? 40 : limit > 110 ? 110 : limit, plat::setInt("noiseLim", limit);
        else if (d == B_ALARM) alarmOn = !alarmOn;
        else if (d == B_CALDN || d == B_CALUP) offset += d == B_CALUP ? 1 : -1, plat::setInt("noiseOff", offset);
        else peak = 0, histLen = 0;
      }
      invalidate();
    }
  }
};

App *create_noise() { return new NoiseApp(); }
