// RetroDesk – Music: an MP3 player for the SD card (folder "Music" by default).
// The list shows the folders and MP3 files of one folder; tapping a song plays it and the other
// songs of that folder become the play queue (next / previous, shuffle, repeat). Playback goes on
// when the window is minimized; closing the window stops it. Files opens .mp3 files here too.
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/audio/player.h"
#include "../../core/audio/sound.h"
#include "../../core/system/fs.h"
#include "../../core/system/platform.h"
#include "../../core/ui/bigtext.h"
#include "../../core/ui/listview.h"
#include "deck.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

using theme::cur;

// ---- play queue (lives outside the window so the next song starts while it is minimized) ----------
namespace {
struct Queue {
  std::vector<std::string> files;
  int cur = -1;
  bool shuffle = false;
  int repeat = 0;   // 0 off, 1 all, 2 one
} Q;

bool isMp3(const char *name) { return !strcmp(fsx::ext(name), "mp3") || !strcmp(fsx::ext(name), "wav"); }

void loadFolder(const char *dir, std::vector<std::string> &out) {
  out.clear();
  std::vector<fsx::Entry> es;
  if (!fsx::list(dir, es)) return;
  char p[220];
  for (auto &e : es)
    if (!e.dir && isMp3(e.name)) {
      fsx::join(p, sizeof(p), dir, e.name);
      out.push_back(p);
    }
}

void playIndex(int i) {
  if (i < 0 || i >= (int)Q.files.size()) return;
  Q.cur = i;
  player::playFile(Q.files[i].c_str());
}

// dir: +1 next, -1 previous. automatic = the song ended by itself.
void advance(int dir, bool automatic) {
  int n = Q.files.size();
  if (!n) return;
  if (automatic && Q.repeat == 2) return playIndex(Q.cur);
  if (Q.shuffle && n > 1) {
    int j = Q.cur;
    while (j == Q.cur) j = rand() % n;
    return playIndex(j);
  }
  int j = Q.cur + dir;
  if (j >= n || j < 0) {
    if (automatic && Q.repeat == 0) return;   // end of the folder
    j = (j + n) % n;
  }
  playIndex(j);
}
}  // namespace

void music_poll() {
  if (player::takeEnded() && player::kind() != player::RADIO) advance(1, true);
}

class MusicApp : public App {
  std::string dir;
  std::vector<fsx::Entry> items;   // ".." first when not at the root
  bool sdOk = true;
  ListView list;
  player::Info pi;
  uint32_t lastChg = 0;
  int vuL = 0, vuR = 0;
  int down = -1;
  bool seeking = false, volDrag = false;
  int seekVal = 0;
  enum { B_PREV, B_PLAY, B_STOP, B_NEXT, B_SHUF, B_REP, B_COUNT };

  Rect lcdRect() const { return Rect(6, 6, clientW() - 12, 104); }
  Rect seekRect() const { return Rect(4, 114, clientW() - 8, 24); }
  Rect btn(int i) const {
    static const int X[] = {6, 54, 110, 158, 214, 258};
    return Rect(X[i], 142, i == B_PLAY ? 52 : 44, 38);
  }
  Rect volRect() const {
    int x = btn(B_REP).right() + 30;
    return Rect(x, 146, clientW() - x - 6, 30);
  }
  Rect pathRect() const { return Rect(6, 186, clientW() - 12, 24); }

  void readDir() {
    items.clear();
    sdOk = fsx::list(dir.c_str(), items);
    std::vector<fsx::Entry> keep;
    if (strcmp(dir.c_str(), fsx::root())) {
      fsx::Entry up = {};
      snprintf(up.name, sizeof(up.name), "..");
      up.dir = true;
      keep.push_back(up);
    }
    for (auto &e : items)
      if (e.dir || isMp3(e.name)) keep.push_back(e);
    items.swap(keep);
    list.count = items.size();
    list.scroll = 0;
    list.sel = -1;
    plat::setStr("musicDir", dir.c_str());
  }

  std::string pathOf(int i) const {
    char p[220];
    fsx::join(p, sizeof(p), dir.c_str(), items[i].name);
    return p;
  }
  bool isPlaying(int i) const { return !items[i].dir && pi.kind == player::LOCAL && pi.state != player::IDLE && pathOf(i) == pi.source; }

  void activate(int i) {
    if (i < 0 || i >= (int)items.size()) return;
    if (items[i].dir) {
      if (!strcmp(items[i].name, "..")) {
        char p[220];
        snprintf(p, sizeof(p), "%s", dir.c_str());
        fsx::parent(p);
        dir = p;
      } else
        dir = pathOf(i);
      readDir();
      invalidate();
      return;
    }
    startFrom(pathOf(i).c_str());
  }

 public:
  void startFrom(const char *path) {
    char folder[220];
    snprintf(folder, sizeof(folder), "%s", path);
    fsx::parent(folder);
    loadFolder(folder, Q.files);
    Q.cur = 0;
    for (size_t k = 0; k < Q.files.size(); k++)
      if (Q.files[k] == path) Q.cur = k;
    if (Q.files.empty()) Q.files.push_back(path);
    if (dir != folder) {
      dir = folder;
      readDir();
    }
    playIndex(Q.cur);
    for (size_t k = 0; k < items.size(); k++)
      if (pathOf(k) == path) list.ensureVisible(k);
    invalidate();
  }

  void onOpen() override {
    Q.shuffle = plat::getInt("mShuf", 0);
    Q.repeat = plat::getInt("mRep", 1);
    char d[200];
    char def[200];
    fsx::join(def, sizeof(def), fsx::root(), "Music");
    plat::getStr("musicDir", d, sizeof(d), fsx::isDir(def) ? def : fsx::root());
    dir = fsx::isDir(d) ? d : fsx::root();
    list.rowH = 30;
    readDir();
    player::info(pi);
  }
  bool onClose() override {
    if (player::kind() == player::LOCAL) player::stop();
    return true;
  }
  bool onBack() override {
    if (strcmp(dir.c_str(), fsx::root())) {
      activate(0);   // ".."
      return true;
    }
    return false;
  }

  uint16_t tickInterval() override { return 120; }
  void onTick(uint32_t now) override {
    bool playing = pi.state == player::PLAYING;
    uint32_t c = player::changes();
    player::info(pi);
    if (c != lastChg) {
      lastChg = c;
      invalidate();   // new song / state: list highlight, buttons, LCD
      return;
    }
    if (playing) {
      int l, r;
      player::levels(l, r);
      vuL = l > vuL ? l : vuL * 6 / 10;   // fast attack, slow fall
      vuR = r > vuR ? r : vuR * 6 / 10;
      invalidate(lcdRect());
      if (!seeking) invalidate(seekRect());
    } else if (vuL || vuR) {
      vuL = vuR = 0;
      invalidate(lcdRect());
    }
    (void)now;
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    uint32_t now = plat::millis();
    // LCD
    Rect L = lcdRect();
    if (s.overlaps(L)) {
      deck::lcd(c, L);
      bool active = pi.kind == player::LOCAL && pi.state != player::IDLE;
      char t[16];
      deck::timeText(t, sizeof(t), active ? pi.posMs : 0);
      big::Rot rot(c, 4096, 0);
      big::digits(rot, L.x + 14, L.y + 12, t, 36, active ? deck::lcdOn() : deck::lcdDim(), hex565(0x112A1C));
      deck::vu(c, Rect(L.right() - 172, L.y + 12, 158, 24), vuL, vuR);
      char fmt[40] = "";
      if (active && pi.sampleRate)
        snprintf(fmt, sizeof(fmt), "%d kbps  %d kHz  %s", pi.bitrate, pi.sampleRate / 1000, pi.channels == 2 ? "stereo" : "mono");
      c.textAligned(Rect(L.x, L.y + 36, L.w - 14, 20), fmt, font_ui, deck::lcdMid(), ALIGN_RIGHT);
      const char *line1 = !snd::available() ? "This board has no speaker" : !active ? "No song playing" : pi.title;
      if (pi.state == player::FAILED && pi.kind == player::LOCAL) line1 = pi.error;
      deck::marquee(c, Rect(L.x + 14, L.y + 56, L.w - 28, 24), line1, font_ui_b, active ? deck::lcdOn() : deck::lcdMid(), now);
      char l2[140];
      if (active && (pi.artist[0] || pi.album[0]))
        snprintf(l2, sizeof(l2), "%s%s%s", pi.artist, pi.artist[0] && pi.album[0] ? " – " : "", pi.album);
      else
        snprintf(l2, sizeof(l2), "%s", active ? "" : "Tap a song in the list below");
      deck::marquee(c, Rect(L.x + 14, L.y + 79, L.w - 28, 22), l2, font_ui, deck::lcdMid(), now);
    }
    // Seek bar
    Rect sk = seekRect();
    bool canSeek = pi.kind == player::LOCAL && pi.durMs > 0 && (pi.state == player::PLAYING || pi.state == player::PAUSED);
    int pm = seeking ? seekVal : pi.durMs ? (int)((uint64_t)pi.posMs * 1000 / pi.durMs) : 0;
    char tl[16], tr[16];
    deck::timeText(tl, sizeof(tl), seeking ? (uint64_t)seekVal * pi.durMs / 1000 : pi.posMs);
    deck::timeText(tr, sizeof(tr), pi.durMs);
    Rect sb(sk.x + 50, sk.y, sk.w - 100, sk.h);
    deck::bar(c, sb, pm > 1000 ? 1000 : pm, canSeek);
    c.textAligned(Rect(sk.x, sk.y, 46, sk.h), canSeek ? tl : "", font_ui, cur.text, ALIGN_RIGHT);
    c.textAligned(Rect(sb.right() + 4, sk.y, 46, sk.h), canSeek ? tr : "", font_ui, cur.text, ALIGN_LEFT);
    // Transport
    bool playing = pi.kind == player::LOCAL && (pi.state == player::PLAYING || pi.state == player::BUFFERING);
    deck::glyphButton(c, btn(B_PREV), deck::G_PREV, down == B_PREV, false, !Q.files.empty());
    deck::glyphButton(c, btn(B_PLAY), playing ? deck::G_PAUSE : deck::G_PLAY, down == B_PLAY, false, true);
    deck::glyphButton(c, btn(B_STOP), deck::G_STOP, down == B_STOP, false, pi.state != player::IDLE && pi.kind == player::LOCAL);
    deck::glyphButton(c, btn(B_NEXT), deck::G_NEXT, down == B_NEXT, false, !Q.files.empty());
    deck::glyphButton(c, btn(B_SHUF), deck::G_SHUFFLE, down == B_SHUF, Q.shuffle);
    deck::glyphButton(c, btn(B_REP), Q.repeat == 2 ? deck::G_REPEAT1 : deck::G_REPEAT, down == B_REP, Q.repeat > 0);
    Rect vr = volRect();
    deck::glyph(c, vr.x - 12, vr.y + vr.h / 2, deck::G_SPEAKER, cur.text);
    deck::bar(c, vr, snd::volume() * 10);
    // Folder
    Rect pr = pathRect();
    const char *shown = dir.c_str() + strlen(fsx::root());
    char lbl[220];
    snprintf(lbl, sizeof(lbl), "SD card%s", shown);
    c.icon(pr.x, pr.y, ICON_FOLDER, 2);
    c.textAligned(Rect(pr.x + 30, pr.y, pr.w - 30, pr.h), lbl, font_ui_b, cur.text, ALIGN_LEFT);
    // List
    list.r = Rect(6, 212, clientW() - 12, clientH() - 218);
    if (s.overlaps(list.r)) {
      list.draw(c, [&](Canvas &cv, const Rect &r, int i, bool hl) {
        const fsx::Entry &e = items[i];
        bool isNow = isPlaying(i);
        uint16_t fg = hl ? cur.selectText : isNow ? cur.accent : cur.text;
        if (isNow) deck::glyph(cv, r.x + 14, r.y + r.h / 2, pi.state == player::PAUSED ? deck::G_PAUSE : deck::G_PLAY, fg);
        else cv.icon(r.x + 4, r.y + 3, e.dir ? ICON_FOLDER : ICON_MUSIC, 2);
        char name[64];
        snprintf(name, sizeof(name), "%s", e.name);
        if (!e.dir)
          if (char *dot = strrchr(name, '.')) *dot = 0;
        if (!strcmp(e.name, "..")) snprintf(name, sizeof(name), "Up one folder");
        cv.textAligned(Rect(r.x + 34, r.y, r.w - 40, r.h), name, isNow ? font_ui_b : font_ui, fg, ALIGN_LEFT);
      });
      if (!sdOk) c.textAligned(Rect(list.r.x, list.r.y + 20, list.r.w, 24), "No SD card", font_ui_b, cur.textDim);
      else if (items.empty() || (items.size() == 1 && !strcmp(items[0].name, "..")))
        c.textWrap(Rect(list.r.x + 16, list.r.y + 40, list.r.w - 32, 80), "No MP3 or WAV files here. Copy songs to the Music folder on the SD card.", font_ui,
                   cur.textDim);
    }
  }

  void press(int b) {
    switch (b) {
      case B_PREV:
        if (pi.posMs > 3000 && pi.kind == player::LOCAL && pi.state == player::PLAYING) player::seek(0);
        else advance(-1, false);
        break;
      case B_NEXT: advance(1, false); break;
      case B_STOP: player::stop(); break;
      case B_PLAY:
        if (pi.kind == player::LOCAL && (pi.state == player::PLAYING || pi.state == player::PAUSED || pi.state == player::BUFFERING)) player::togglePause();
        else if (Q.cur >= 0 && Q.cur < (int)Q.files.size()) playIndex(Q.cur);
        else
          for (size_t k = 0; k < items.size(); k++)
            if (!items[k].dir) {
              startFrom(pathOf(k).c_str());
              break;
            }
        break;
      case B_SHUF:
        Q.shuffle = !Q.shuffle;
        plat::setInt("mShuf", Q.shuffle);
        break;
      case B_REP:
        Q.repeat = (Q.repeat + 1) % 3;
        plat::setInt("mRep", Q.repeat);
        break;
    }
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    // seek bar
    Rect sk = seekRect(), sb(sk.x + 50, sk.y, sk.w - 100, sk.h);
    bool canSeek = pi.kind == player::LOCAL && pi.durMs > 0 && (pi.state == player::PLAYING || pi.state == player::PAUSED);
    if (e.type == EV_DOWN && e.button == BTN_LEFT && canSeek && sb.contains(x, y)) seeking = true;
    if (seeking) {
      seekVal = deck::barValue(sb, x);
      if (e.type == EV_UP) {
        seeking = false;
        player::seek(seekVal / 1000.0f);
      }
      invalidate(sk);
      return;
    }
    // volume
    Rect vr = volRect();
    if (e.type == EV_DOWN && e.button == BTN_LEFT && vr.contains(x, y)) volDrag = true;
    if (volDrag) {
      snd::setVolume(deck::barValue(vr, x) / 10);
      if (e.type == EV_UP) {
        volDrag = false;
        plat::setInt("volume", snd::volume());
      }
      invalidate(vr);
      return;
    }
    // buttons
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
    // list
    bool redraw = false;
    int tapped = list.mouse(e, x, y, redraw);
    if (tapped >= 0) {
      list.sel = tapped;
      activate(tapped);
      redraw = true;
    }
    if (redraw) invalidate(list.r);
  }
};

App *create_music() { return new MusicApp(); }

void music_open(const char *path) {
  Window *w = wm::openById("music");
  if (w && w->app) ((MusicApp *)w->app)->startFrom(path);
}
