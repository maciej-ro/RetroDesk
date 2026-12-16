// RetroDesk – Tuner: a chromatic tuner (microphone) and a metronome (speaker).
// Pitch detection: the microphone signal is reduced to 8 kHz and run through the YIN method
// (difference function, cumulative mean normalisation, parabolic interpolation), integer maths only
// because the ESP32-C6 has no floating point unit for the heavy part.
#include "../../core/window/app.h"
#include "../../core/audio/sound.h"
#include "../../core/system/platform.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

using theme::cur;

class TunerApp : public App {
  // ---- shared ----
  int tab = 0;   // 0 tuner, 1 metronome
  int down = -1;
  // ---- tuner ----
  static const int N8 = 640, MAXLAG = 160, MINLAG = 6;   // 8 kHz: 50 Hz .. 1.3 kHz
  int16_t s8[N8];
  int filled = 0;
  int32_t diff[MAXLAG + 1];
  float freq = 0, cents = 0, shownCents = 0;
  int note = -1, level = 0;   // level 0..100 (input loudness)
  uint32_t lastPitch = 0;
  bool micOk = false;
  // ---- metronome ----
  int bpm = 100, beats = 4, beat = -1;
  bool playing = false;
  uint32_t nextBeat = 0, tapT[4] = {0};
  int taps = 0;

  enum { B_TAB_T, B_TAB_M, B_MINUS, B_PLUS, B_BEATS, B_PLAY, B_TAP, B_COUNT };
  Rect btn(int i) const {
    int W = clientW();
    switch (i) {
      case B_TAB_T: return Rect(4, 4, 110, 32);
      case B_TAB_M: return Rect(118, 4, 120, 32);
      case B_MINUS: return Rect(20, 150, 60, 44);
      case B_PLUS: return Rect(W - 80, 150, 60, 44);
      case B_BEATS: return Rect(20, clientH() - 50, 110, 40);
      case B_PLAY: return Rect(W / 2 - 60, clientH() - 50, 120, 40);
      default: return Rect(W - 130, clientH() - 50, 110, 40);
    }
  }
  bool visible(int i) const { return i <= B_TAB_M || tab == 1; }

  static const char *noteName(int n) {
    static const char *N[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return N[(n % 12 + 12) % 12];
  }

  void detect() {
    // energy for the level meter
    int64_t e = 0;
    for (int i = 0; i < N8; i++) e += (int32_t)s8[i] * s8[i];
    float rms = sqrtf((float)(e / N8));
    level = rms < 1 ? 0 : (int)(20 * log10f(rms / 32768.0f) * 1.6f + 100);
    level = level < 0 ? 0 : level > 100 ? 100 : level;
    if (rms < 120) {   // too quiet: no note
      freq = 0;
      return;
    }
    const int W = N8 - MAXLAG;
    // difference function on samples scaled to 12 bits (no overflow in 32 bits per term)
    diff[0] = 0;
    for (int tau = 1; tau <= MAXLAG; tau++) {
      int64_t sum = 0;
      for (int i = 0; i < W; i++) {
        int32_t d = (s8[i] >> 4) - (s8[i + tau] >> 4);
        sum += d * d;
      }
      diff[tau] = (int32_t)(sum >> 4);
    }
    // cumulative mean normalised difference, first dip under the threshold
    int64_t run = 0;
    int best = -1;
    float bestVal = 1;
    for (int tau = 1; tau <= MAXLAG; tau++) {
      run += diff[tau];
      float d = run ? (float)diff[tau] * tau / run : 1;
      if (tau >= MINLAG && d < 0.15f) {
        while (tau + 1 <= MAXLAG) {   // walk to the bottom of the dip
          int64_t r2 = run + diff[tau + 1];
          float d2 = (float)diff[tau + 1] * (tau + 1) / r2;
          if (d2 >= d) break;
          run = r2;
          d = d2;
          tau++;
        }
        best = tau;
        bestVal = d;
        break;
      }
    }
    if (best < 0 || bestVal > 0.15f) {
      freq = 0;
      return;
    }
    float t = best;
    if (best > 1 && best < MAXLAG) {   // parabolic interpolation
      float a = diff[best - 1], b = diff[best], c = diff[best + 1];
      float den = a - 2 * b + c;
      if (den != 0) t += 0.5f * (a - c) / den;
    }
    freq = 8000.0f / t;
    float midi = 69 + 12 * log2f(freq / 440.0f);
    note = (int)lroundf(midi);
    cents = (midi - note) * 100;
  }

  void startMic() {
    micOk = snd::micStart();
    filled = 0;
  }

 public:
  void onOpen() override {
    bpm = plat::getInt("metBpm", 100);
    beats = plat::getInt("metBeats", 4);
    startMic();
  }
  bool onClose() override {
    snd::micStop();
    return true;
  }
  uint16_t tickInterval() override { return 10; }
  void onTick(uint32_t now) override {
    if (tab == 0 && micOk) {
      // read what the microphone captured, keep the newest N8 samples at 8 kHz
      int16_t raw[512];
      int n = snd::micRead(raw, 512, 0) / 2;   // pairs of 16 kHz samples -> 8 kHz
      if (n > N8) n = N8;
      if (filled + n > N8) {   // drop the oldest samples in one go
        int drop = filled + n - N8;
        memmove(s8, s8 + drop, (filled - drop) * 2);
        filled -= drop;
      }
      for (int i = 0; i < n; i++) s8[filled++] = (raw[2 * i] + raw[2 * i + 1]) / 2;
      if (filled == N8 && now - lastPitch > 120) {
        lastPitch = now;
        detect();
        invalidate();
      }
      if (freq > 0) {
        float ns = shownCents + (cents - shownCents) * 0.3f;   // smooth needle
        if (fabsf(ns - shownCents) > 0.3f) {
          shownCents = ns;
          invalidate();
        }
      }
    }
    if (playing && (int32_t)(now - nextBeat) >= 0) {
      beat = (beat + 1) % beats;
      snd::play(beat == 0 ? snd::S_TOCK : snd::S_TICK);
      nextBeat += 60000 / bpm;
      if ((int32_t)(now - nextBeat) > 0) nextBeat = now + 60000 / bpm;   // fell behind
      if (tab == 1) invalidate();
    }
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    ui::button(c, btn(B_TAB_T), "Tuner", tab == 0 || down == B_TAB_T, true);
    ui::button(c, btn(B_TAB_M), "Metronome", tab == 1 || down == B_TAB_M, true);
    int W = clientW(), H = clientH();
    if (tab == 0) {
      Rect a(4, 42, W - 8, H - 46);
      c.fillRect(a, hex565(0x101418));
      if (!micOk) {
        c.textWrap(Rect(a.x + 20, a.y + 40, a.w - 40, 120), "No microphone found on this board.", font_ui, 0xFFFF);
        return;
      }
      bool has = freq > 0;
      float cc = has ? shownCents : 0;
      bool inTune = has && fabsf(cents) < 5;
      uint16_t col = !has ? hex565(0x606870) : inTune ? hex565(0x3CDC6C) : fabsf(cents) < 20 ? hex565(0xF5D33B) : hex565(0xF06040);
      // note name
      char nm[16] = "–";
      if (has) snprintf(nm, sizeof(nm), "%s%d", noteName(note), note / 12 - 1);
      c.textAligned(Rect(a.x, a.y + 14, a.w, 60), nm, font_big, col);
      // scale -50..+50 cents with the needle
      int cx = a.x + a.w / 2, sy = a.y + 120, half = a.w / 2 - 30;
      for (int k = -50; k <= 50; k += 10) {
        int x = cx + k * half / 50;
        c.vline(x, sy - (k == 0 ? 22 : k % 50 == 0 ? 16 : 10), k == 0 ? 22 : k % 50 == 0 ? 16 : 10, k == 0 ? 0xFFFF : hex565(0x707880));
      }
      c.fillRect(cx - half / 10, sy + 4, half / 5, 6, hex565(0x1E6B2A));
      if (has) {
        int nx = cx + (int)(cc * half / 50);
        c.fillRect(nx - 3, sy - 30, 6, 44, col);
        c.fillCircle(nx, sy + 20, 7, col);
      }
      char t[48];
      if (has) snprintf(t, sizeof(t), "%.1f Hz   %+d cents", freq, (int)lroundf(cents));
      else snprintf(t, sizeof(t), "Play a note");
      c.textAligned(Rect(a.x, sy + 34, a.w, 26), t, font_ui_b, 0xFFFF);
      // guitar strings, the nearest one is lit
      static const int GUITAR[6] = {40, 45, 50, 55, 59, 64};   // E2 A2 D3 G3 B3 E4
      int near = -1;
      if (has)
        for (int i = 0; i < 6; i++)
          if (abs(note - GUITAR[i]) <= 2 && (near < 0 || abs(note - GUITAR[i]) < abs(note - GUITAR[near]))) near = i;
      int bw = (a.w - 40) / 6;
      for (int i = 0; i < 6; i++) {
        Rect r(a.x + 20 + i * bw, a.y + a.h - 92, bw - 8, 34);
        bool on = i == near;
        c.fillRoundRect(r.x, r.y, r.w, r.h, 6, on ? col : hex565(0x283038));
        char sn[16];
        snprintf(sn, sizeof(sn), "%s%d", noteName(GUITAR[i]), GUITAR[i] / 12 - 1);
        c.textAligned(r, sn, font_ui_b, on ? 0x0000 : hex565(0xC0C8D0));
      }
      // input level
      Rect lv(a.x + 20, a.y + a.h - 36, a.w - 40, 12);
      c.fillRect(lv, hex565(0x283038));
      c.fillRect(lv.x, lv.y, lv.w * level / 100, lv.h, level > 85 ? hex565(0xF06040) : hex565(0x2F6FDB));
      c.text(lv.x, lv.y - 20, "Microphone", font_ui, hex565(0x808890));
    } else {
      // metronome
      char t[16];
      snprintf(t, sizeof(t), "%d", bpm);
      c.textAligned(Rect(0, 130, W, 80), t, font_big, cur.text);
      c.textAligned(Rect(0, 196, W, 24), "beats per minute", font_ui, cur.textDim);
      for (int i = B_MINUS; i < B_COUNT; i++) {
        char l[16];
        if (i == B_BEATS) snprintf(l, sizeof(l), "%d beats", beats);
        else snprintf(l, sizeof(l), "%s", i == B_MINUS ? "–" : i == B_PLUS ? "+" : i == B_PLAY ? (playing ? "Stop" : "Start") : "Tap");
        ui::button(c, btn(i), l, down == i, true);
      }
      // beat lights
      int bw = 40, gap = 14, total = beats * bw + (beats - 1) * gap, x0 = (W - total) / 2;
      for (int i = 0; i < beats; i++) {
        bool on = playing && i == beat;
        uint16_t col = on ? (i == 0 ? hex565(0xE0383C) : hex565(0x3CB043)) : hex565(0x909090);
        c.fillCircle(x0 + i * (bw + gap) + bw / 2, 80, on ? 18 : 12, col);
      }
      c.textAligned(Rect(0, 236, W, 24), "Wheel: tempo   Tap: tap the beat", font_ui, cur.textDim);
    }
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    int hit = -1;
    for (int i = 0; i < B_COUNT; i++)
      if (visible(i) && btn(i).contains(x, y)) hit = i;
    if (e.type == EV_WHEEL && tab == 1) {
      bpm += e.wheel * (bpm >= 120 ? 4 : 2);
      bpm = bpm < 30 ? 30 : bpm > 240 ? 240 : bpm;
      plat::setInt("metBpm", bpm);
      invalidate();
      return;
    }
    if (e.type == EV_DOWN && e.button == BTN_LEFT && hit >= 0) {
      down = hit;
      invalidate();
      if (hit == B_TAP) {   // tap tempo: average of the last taps
        uint32_t now = plat::millis();
        if (taps && now - tapT[(taps - 1) % 4] > 2000) taps = 0;
        tapT[taps % 4] = now;
        taps++;
        int n = taps < 4 ? taps : 4;
        if (n >= 2) {
          uint32_t first = tapT[(taps - n) % 4];
          int b = (int)(60000.0f * (n - 1) / (now - first) + 0.5f);
          if (b >= 30 && b <= 240) bpm = b, plat::setInt("metBpm", bpm);
        }
        snd::play(snd::S_TICK);
      }
      return;
    }
    if (e.type != EV_UP || down < 0) return;
    int d = down;
    down = -1;
    invalidate();
    if (d != hit) return;
    if (d == B_TAB_T && tab != 0) {
      tab = 0;
      startMic();
    } else if (d == B_TAB_M && tab != 1) {
      tab = 1;
      snd::micStop();   // the speaker clicks would confuse the tuner anyway
      micOk = false;
    } else if (d == B_MINUS || d == B_PLUS) {
      bpm += d == B_PLUS ? 1 : -1;
      bpm = bpm < 30 ? 30 : bpm > 240 ? 240 : bpm;
      plat::setInt("metBpm", bpm);
    } else if (d == B_BEATS) {
      beats = beats == 4 ? 3 : beats == 3 ? 6 : beats == 6 ? 2 : 4;
      plat::setInt("metBeats", beats);
      beat = -1;
    } else if (d == B_PLAY) {
      playing = !playing;
      beat = -1;
      nextBeat = plat::millis();
    }
  }
};

App *create_tuner() { return new TunerApp(); }
