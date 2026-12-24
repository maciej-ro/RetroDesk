// RetroDesk – Recorder (dictaphone): records the microphone to WAV files in "Recordings" on
// the SD card and plays them back. Recording goes on when the window is minimized; closing the
// window while recording asks first.
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/window/dialogs.h"
#include "../../core/audio/player.h"
#include "../../core/audio/recorder.h"
#include "../../core/audio/sound.h"
#include "../../core/gfx/display.h"
#include "../../core/system/fs.h"
#include "../../core/system/platform.h"
#include "../../core/ui/bigtext.h"
#include "../../core/ui/listview.h"
#include "../music/deck.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <algorithm>
#include <string>
#include <vector>

using theme::cur;

namespace recapp {
struct Rec {
  std::string name;   // file name
  uint32_t ms;        // length
  uint32_t bytes;
};

// length of a WAV file from its header (works for files that are still being written)
uint32_t wavLength(const char *path, uint32_t fileSize) {
  display::BusGuard bus;
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  uint8_t h[64];
  size_t n = fread(h, 1, sizeof(h), f);
  fclose(f);
  if (n < 44 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return 0;
  int tag = h[20] | h[21] << 8, ch = h[22] | h[23] << 8;
  uint32_t rate = h[24] | h[25] << 8 | h[26] << 16;
  int block = h[32] | h[33] << 8;
  if (!rate || !ch) return 0;
  uint32_t hdr = tag == 0x11 ? 60 : 44, data = fileSize > hdr ? fileSize - hdr : 0;
  if (tag == 1) return (uint32_t)((uint64_t)data / (ch * 2) * 1000 / rate);
  if (tag == 0x11 && block) return (uint32_t)((uint64_t)data / block * ((block - 4) * 2 + 1) * 1000 / rate);
  return 0;
}
}  // namespace recapp
using namespace recapp;

class RecorderApp : public App {
  std::vector<Rec> recs;
  ListView list;
  recorder::Status rs;
  player::Info pi;
  uint32_t lastChg = 0;
  int down = -1;
  bool longMode = false, vox = false;
  int micMode = 1;   // 0 near, 1 normal, 2 room
  bool cardOk = true;
  uint64_t freeB = 0;
  enum { B_REC, B_PAUSE, B_MIC, B_LONG, B_VOX, B_PLAY, B_RENAME, B_DELETE, B_COUNT };

  std::string dir() const {
    char p[200];
    fsx::join(p, sizeof(p), fsx::root(), "Recordings");
    return p;
  }
  std::string pathOf(int i) const {
    char p[220];
    fsx::join(p, sizeof(p), dir().c_str(), recs[i].name.c_str());
    return p;
  }

  Rect lcdRect() const { return Rect(6, 6, clientW() - 12, 112); }
  Rect btn(int i) const {
    switch (i) {
      case B_REC: return Rect(6, 124, 64, 46);
      case B_PAUSE: return Rect(74, 124, 52, 46);
      case B_MIC: return Rect(134, 124, (clientW() - 146) / 3, 46);
      case B_LONG: return Rect(138 + (clientW() - 146) / 3, 124, (clientW() - 146) / 3, 46);
      case B_VOX: return Rect(142 + 2 * (clientW() - 146) / 3, 124, (clientW() - 146) / 3, 46);
      case B_PLAY: return Rect(clientW() - 254, 176, 76, 28);
      case B_RENAME: return Rect(clientW() - 174, 176, 82, 28);
      default: return Rect(clientW() - 88, 176, 82, 28);
    }
  }

  void readList() {
    recs.clear();
    std::string d = dir();
    std::vector<fsx::Entry> es;
    cardOk = fsx::isDir(fsx::root());
    if (fsx::list(d.c_str(), es))
      for (auto &e : es)
        if (!e.dir && !strcmp(fsx::ext(e.name), "wav")) {
          char p[220];
          fsx::join(p, sizeof(p), d.c_str(), e.name);
          if (rs.active && !strcmp(p, rs.path)) continue;   // the one being recorded
          recs.push_back({e.name, wavLength(p, e.size), e.size});
        }
    // newest first (names start with the date)
    std::reverse(recs.begin(), recs.end());
    list.count = recs.size();
    list.clamp();
    uint64_t total;
    if (!fsx::space(total, freeB)) freeB = 0;
  }

  void newName(char *out, int n) {
    std::string d = dir();
    struct tm t;
    char name[64];
    if (plat::localTime(&t)) {
      char base[40];
      strftime(base, sizeof(base), "%Y-%m-%d %H-%M-%S", &t);
      for (int k = 1; k < 100; k++) {
        if (k == 1) snprintf(name, sizeof(name), "%s.wav", base);
        else snprintf(name, sizeof(name), "%s (%d).wav", base, k);
        fsx::join(out, n, d.c_str(), name);
        if (!fsx::exists(out)) return;
      }
    }
    for (int k = 1; k < 1000; k++) {
      snprintf(name, sizeof(name), "Recording %03d.wav", k);
      fsx::join(out, n, d.c_str(), name);
      if (!fsx::exists(out)) return;
    }
  }

  void startRec() {
    std::string d = dir();
    if (!fsx::isDir(d.c_str())) fsx::makeDir(d.c_str());
    static const int GAIN[] = {24, 30, 36};
    snd::micGain(GAIN[micMode]);
    char p[220];
    newName(p, sizeof(p));
    recorder::start(p, longMode ? recorder::ADPCM : recorder::PCM16, vox);
    recorder::status(rs);
    readList();
  }
  void stopRec() {
    recorder::stop();
    recorder::status(rs);
    readList();
    list.sel = 0;
    list.scroll = 0;
  }

  // an option button: caption above, value below
  void option(Canvas &c, int b, const char *caption, const char *value) {
    Rect r = btn(b);
    bool en = !rs.active;
    ui::button(c, r, "", down == b, en);
    int d = down == b && !theme::cur.flat ? 1 : 0;
    c.textAligned(Rect(r.x + d, r.y + 3 + d, r.w, 20), caption, font_ui, cur.textDim);
    c.textAligned(Rect(r.x + d, r.y + 21 + d, r.w, 22), value, font_ui_b, en ? cur.text : cur.textDim);
  }

  bool isPlayingRow(int i) const {
    return pi.kind == player::LOCAL && (pi.state == player::PLAYING || pi.state == player::PAUSED) && pathOf(i) == pi.source;
  }

 public:
  void onOpen() override {
    longMode = plat::getInt("recLong", 0);
    vox = plat::getInt("recVox", 0);
    micMode = plat::getInt("recMic", 1);
    list.rowH = 30;
    readList();
    recorder::status(rs);
    player::info(pi);
  }
  bool onClose() override {
    recorder::status(rs);
    if (rs.active) {
      dialogs::confirm("Recorder", "Stop the recording and close?", [this](bool yes) {
        if (!yes) return;
        recorder::stop();
        wm::close(win);
      });
      return false;
    }
    if (pi.kind == player::LOCAL && strstr(pi.source, "/Recordings/")) player::stop();
    return true;
  }

  uint16_t tickInterval() override { return 100; }
  void onTick(uint32_t) override {
    bool was = rs.active;
    recorder::status(rs);
    if (was && !rs.active) readList();   // stopped (or the card filled up)
    uint32_t c = player::changes();
    player::info(pi);
    if (c != lastChg) {
      lastChg = c;
      invalidate();
      return;
    }
    if (rs.active) {
      invalidate(lcdRect());
      invalidate(btn(B_REC));
    } else if (pi.kind == player::LOCAL && pi.state == player::PLAYING)
      invalidate(lcdRect());
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    uint32_t now = plat::millis();
    bool playing = pi.kind == player::LOCAL && (pi.state == player::PLAYING || pi.state == player::PAUSED) && strstr(pi.source, "/Recordings/");
    // LCD: time, state, waveform
    Rect L = lcdRect();
    if (s.overlaps(L)) {
      deck::lcd(c, L);
      char t[16];
      uint32_t ms = rs.active ? rs.ms : playing ? pi.posMs : 0;
      uint32_t sec = ms / 1000;
      snprintf(t, sizeof(t), "%02u:%02u", (unsigned)(sec / 60), (unsigned)(sec % 60));
      big::Rot rot(c, 4096, 0);
      big::digits(rot, L.x + 14, L.y + 10, t, 36, rs.active || playing ? deck::lcdOn() : deck::lcdDim(), hex565(0x112A1C));
      // state
      const char *st;
      uint16_t col = deck::lcdMid();
      char b[160];
      if (rs.active) {
        st = rs.paused ? "Paused" : rs.voxQuiet ? "Waiting for a voice" : "Recording";
        if (!rs.paused && !rs.voxQuiet) {
          col = hex565(0xF05050);
          if ((now / 500) % 2) c.fillCircle(L.right() - 22, L.y + 22, 7, col);
        }
      } else if (rs.error[0]) {
        st = rs.error;
        col = hex565(0xF07070);
      } else if (playing) {
        snprintf(b, sizeof(b), "%s  %s", pi.state == player::PAUSED ? "Paused" : "Playing", pi.title);
        st = b;
      } else
        st = !snd::micAvailable() ? "This board has no microphone" : !cardOk ? "Put in an SD card" : "Ready";
      c.textAligned(Rect(L.x + 120, L.y + 10, L.w - 150, 24), st, font_ui_b, col, ALIGN_RIGHT);
      // size / free space
      char info[64] = "";
      if (rs.active) {
        char sz[16];
        fsx::sizeText(rs.bytes, sz, sizeof(sz));
        uint32_t perHour = longMode ? 29 : 115;   // MB
        if (freeB) snprintf(info, sizeof(info), "%s   room for %u h more", sz, (unsigned)(freeB / 1000000 / perHour));
        else snprintf(info, sizeof(info), "%s", sz);
      } else if (freeB) {
        char fr[16];
        fsx::sizeText(freeB, fr, sizeof(fr));
        snprintf(info, sizeof(info), "%s free", fr);
      }
      c.textAligned(Rect(L.x + 120, L.y + 34, L.w - 134, 18), info, font_ui, deck::lcdMid(), ALIGN_RIGHT);
      // waveform (mirrored peaks), newest on the right
      Rect w(L.x + 12, L.y + 58, L.w - 24, L.h - 64);
      int cols = w.w / 3;
      uint8_t h[160];
      if (cols > 160) cols = 160;
      if (rs.active) recorder::history(h, cols);
      else memset(h, 0, sizeof(h));
      int mid = w.y + w.h / 2;
      c.hline(w.x, mid, w.w, deck::lcdDim());
      for (int i = 0; i < cols; i++) {
        int v = h[i] * 3 / 2;
        if (v > 100) v = 100;
        int hh = v * (w.h / 2) / 100;
        if (hh) c.fillRect(w.x + i * 3, mid - hh, 2, hh * 2 + 1, i > cols - 4 ? deck::lcdOn() : deck::lcdMid());
      }
    }
    // record / stop button: a red circle or a square
    Rect rb = btn(B_REC);
    ui::button(c, rb, "", down == B_REC, snd::micAvailable() && cardOk);
    if (rs.active) c.fillRect(rb.x + rb.w / 2 - 9, rb.y + rb.h / 2 - 9, 18, 18, cur.text);
    else c.fillCircle(rb.x + rb.w / 2, rb.y + rb.h / 2, 12, snd::micAvailable() && cardOk ? hex565(0xE03030) : cur.textDim);
    deck::glyphButton(c, btn(B_PAUSE), rs.paused ? deck::G_PLAY : deck::G_PAUSE, down == B_PAUSE, false, rs.active);
    static const char *MIC[] = {"Near", "Normal", "Room"};
    option(c, B_MIC, "Mic", MIC[micMode]);
    option(c, B_LONG, "Quality", longMode ? "Long" : "Best");
    option(c, B_VOX, "Voice only", vox ? "On" : "Off");
    // list header + actions
    c.textAligned(Rect(8, 176, 150, 28), "Recordings", font_ui_b, cur.text, ALIGN_LEFT);
    bool sel = list.sel >= 0 && list.sel < (int)recs.size();
    bool selPlaying = sel && isPlayingRow(list.sel) && pi.state == player::PLAYING;
    ui::button(c, btn(B_PLAY), selPlaying ? "Pause" : "Play", down == B_PLAY, sel && !rs.active);
    ui::button(c, btn(B_RENAME), "Rename", down == B_RENAME, sel && !rs.active);
    ui::button(c, btn(B_DELETE), "Delete", down == B_DELETE, sel && !rs.active);
    // list
    list.r = Rect(6, 208, clientW() - 12, clientH() - 214);
    if (s.overlaps(list.r)) {
      list.draw(c, [&](Canvas &cv, const Rect &r, int i, bool hl) {
        const Rec &e = recs[i];
        bool on = isPlayingRow(i);
        uint16_t fg = hl ? cur.selectText : on ? cur.accent : cur.text;
        if (on) deck::glyph(cv, r.x + 14, r.y + r.h / 2, pi.state == player::PAUSED ? deck::G_PAUSE : deck::G_PLAY, fg);
        else cv.icon(r.x + 4, r.y + 3, ICON_RECORDER, 2);
        char nm[64];
        snprintf(nm, sizeof(nm), "%s", e.name.c_str());
        if (char *dot = strrchr(nm, '.')) *dot = 0;
        char right[32], sz[16];
        fsx::sizeText(e.bytes, sz, sizeof(sz));
        uint32_t sec = e.ms / 1000;
        snprintf(right, sizeof(right), "%u:%02u   %s", (unsigned)(sec / 60), (unsigned)(sec % 60), sz);
        int rw = Canvas::textWidth(right, font_ui);
        Rect o = cv.clip();
        cv.setClip(o.intersect(Rect(cv.originX() + r.x + 34, cv.originY() + r.y, r.w - 48 - rw, r.h)));
        cv.textAligned(Rect(r.x + 34, r.y, 1000, r.h), nm, on ? font_ui_b : font_ui, fg, ALIGN_LEFT);
        cv.setClip(o);
        cv.textAligned(Rect(r.x, r.y, r.w - 6, r.h), right, font_ui, hl ? cur.selectText : cur.textDim, ALIGN_RIGHT);
      });
      if (recs.empty())
        c.textWrap(Rect(list.r.x + 16, list.r.y + 24, list.r.w - 32, 80),
                   cardOk ? "No recordings yet. Tap the red button to record." : "The recordings are saved on the SD card – put one in.", font_ui,
                   cur.textDim);
    }
  }

  void press(int b) {
    bool sel = list.sel >= 0 && list.sel < (int)recs.size();
    switch (b) {
      case B_REC:
        if (rs.active) stopRec();
        else if (snd::micAvailable() && cardOk) startRec();
        break;
      case B_PAUSE:
        if (rs.active) recorder::togglePause();
        break;
      case B_MIC:
        if (rs.active) break;
        micMode = (micMode + 1) % 3;
        plat::setInt("recMic", micMode);
        break;
      case B_LONG:
        if (rs.active) break;
        longMode = !longMode;
        plat::setInt("recLong", longMode);
        break;
      case B_VOX:
        if (rs.active) break;
        vox = !vox;
        plat::setInt("recVox", vox);
        break;
      case B_PLAY:
        if (!sel || rs.active) break;
        if (isPlayingRow(list.sel)) player::togglePause();
        else player::playFile(pathOf(list.sel).c_str());
        break;
      case B_RENAME: {
        if (!sel || rs.active) break;
        std::string old = pathOf(list.sel);
        char nm[64];
        snprintf(nm, sizeof(nm), "%s", recs[list.sel].name.c_str());
        if (char *dot = strrchr(nm, '.')) *dot = 0;
        dialogs::prompt("Rename", "New name:", nm, [this, old](const char *txt) {
          if (!txt || !txt[0] || strchr(txt, '/')) return;
          char np[220], fn[80];
          snprintf(fn, sizeof(fn), "%s.wav", txt);
          fsx::join(np, sizeof(np), dir().c_str(), fn);
          if (pi.source == old) player::stop();
          if (!fsx::renameTo(old.c_str(), np)) wm::message("Rename", "Could not rename the file.");
          readList();
          invalidate();
        });
        break;
      }
      case B_DELETE: {
        if (!sel || rs.active) break;
        std::string p = pathOf(list.sel);
        char q[120];
        snprintf(q, sizeof(q), "Delete \"%s\"?", recs[list.sel].name.c_str());
        dialogs::confirm("Delete", q, [this, p](bool yes) {
          if (!yes) return;
          if (p == pi.source) player::stop();
          fsx::removeAll(p.c_str());
          list.sel = -1;
          readList();
          invalidate();
        });
        break;
      }
    }
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    int hit = -1;
    for (int i = 0; i < B_COUNT; i++)
      if (btn(i).contains(x, y)) hit = i;
    if (e.type == EV_DOWN && e.button == BTN_LEFT && hit >= 0) {
      down = hit;
      invalidate(btn(hit));
      return;
    }
    if (down >= 0) {
      if (e.type == EV_UP) {
        int d = down;
        down = -1;
        if (d == hit) press(d);
        invalidate();
      }
      return;
    }
    bool redraw = false;
    int tapped = list.mouse(e, x, y, redraw);
    if (tapped >= 0 && tapped < (int)recs.size()) {
      list.sel = tapped;
      if (!rs.active) player::playFile(pathOf(tapped).c_str());   // tap = listen
      redraw = true;
      invalidate();
    }
    if (redraw) invalidate(list.r);
  }
};

App *create_recorder() { return new RecorderApp(); }
