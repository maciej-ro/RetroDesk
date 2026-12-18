// RetroDesk – StreamPad: big shortcut keys for the computer over Bluetooth (the board pretends to
// be a keyboard). Pages: Media, Meetings (Teams / Zoom / Meet), Desktop (Windows shortcuts),
// OBS (F13–F24, to assign in OBS) and your own pages from streampad.txt on the SD card:
//   [Page name]
//   Label | ctrl+shift+m        (keys: ctrl shift alt win, a–z 0–9 f1–f24 enter esc tab space …,
//   Play  | playpause            media: playpause next prev stop mute volup voldown calc browser mail)
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/system/blekbd.h"
#include "../../core/system/fs.h"
#include "../../core/system/platform.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <string>
#include <vector>

using theme::cur;

namespace streampad {
struct Key {
  std::string label, hint;
  uint8_t mods = 0;
  uint16_t usage = 0;
  bool media = false;
};
struct Page {
  std::string name;
  uint32_t color;
  std::vector<Key> keys;
};

using namespace blekbd;
enum : uint16_t { M_PLAY = 0xCD, M_NEXT = 0xB5, M_PREV = 0xB6, M_STOP = 0xB7, M_MUTE = 0xE2, M_VUP = 0xE9, M_VDN = 0xEA, M_CALC = 0x192, M_WEB = 0x196, M_MAIL = 0x18A };

Key k(const char *label, const char *hint, uint8_t mods, uint16_t usage) { return Key{label, hint, mods, usage, false}; }
Key m(const char *label, uint16_t usage) { return Key{label, "media key", 0, usage, true}; }
uint8_t letter(char c) { return 0x04 + (c - 'a'); }

// "ctrl+shift+m" -> key; false if a part is unknown
bool parseCombo(const char *s, Key &out) {
  out.mods = 0;
  out.usage = 0;
  out.media = false;
  char buf[64];
  snprintf(buf, sizeof(buf), "%s", s);
  for (char *t = strtok(buf, "+ "); t; t = strtok(nullptr, "+ ")) {
    for (char *p = t; *p; p++) *p = tolower(*p);
    static const struct {
      const char *n;
      uint16_t u;
      bool media;
    } NAMES[] = {{"enter", 0x28, false}, {"esc", 0x29, false}, {"backspace", 0x2A, false}, {"tab", 0x2B, false}, {"space", 0x2C, false}, {"-", 0x2D, false}, {"=", 0x2E, false}, {"delete", 0x4C, false}, {"home", 0x4A, false},
                 {"end", 0x4D, false}, {"pgup", 0x4B, false}, {"pgdn", 0x4E, false}, {"right", 0x4F, false}, {"left", 0x50, false}, {"down", 0x51, false}, {"up", 0x52, false}, {"printscreen", 0x46, false},
                 {"playpause", M_PLAY, true}, {"next", M_NEXT, true}, {"prev", M_PREV, true}, {"stop", M_STOP, true}, {"mute", M_MUTE, true},
                 {"volup", M_VUP, true}, {"voldown", M_VDN, true}, {"calc", M_CALC, true}, {"browser", M_WEB, true}, {"mail", M_MAIL, true}};
    if (!strcmp(t, "ctrl")) out.mods |= CTRL;
    else if (!strcmp(t, "shift")) out.mods |= SHIFT;
    else if (!strcmp(t, "alt")) out.mods |= ALT;
    else if (!strcmp(t, "win") || !strcmp(t, "cmd") || !strcmp(t, "gui")) out.mods |= GUI;
    else if (strlen(t) == 1 && t[0] >= 'a' && t[0] <= 'z') out.usage = letter(t[0]);
    else if (strlen(t) == 1 && t[0] >= '1' && t[0] <= '9') out.usage = 0x1E + (t[0] - '1');
    else if (!strcmp(t, "0")) out.usage = 0x27;
    else if (t[0] == 'f' && atoi(t + 1) >= 1 && atoi(t + 1) <= 24) {
      int n = atoi(t + 1);
      out.usage = n <= 12 ? 0x3A + n - 1 : 0x68 + n - 13;
    } else {
      bool found = false;
      for (auto &nm : NAMES)
        if (!strcmp(t, nm.n)) out.usage = nm.u, out.media = nm.media, found = true;
      if (!found) return false;
    }
  }
  return out.usage || out.mods;
}

std::vector<Page> builtIn() {
  std::vector<Page> p;
  p.push_back({"Media", 0x2F6FDB, {m("Play / Pause", M_PLAY), m("Previous", M_PREV), m("Next", M_NEXT), m("Volume -", M_VDN), m("Mute", M_MUTE),
                                   m("Volume +", M_VUP), m("Stop", M_STOP), m("Calculator", M_CALC), m("Browser", M_WEB), m("Mail", M_MAIL),
                                   k("Full screen", "F11", 0, 0x44), k("Print screen", "PrtSc", 0, 0x46)}});
  p.push_back({"Meetings", 0x3CB043,
               {k("Teams mic", "Ctrl+Shift+M", CTRL | SHIFT, letter('m')), k("Teams camera", "Ctrl+Shift+O", CTRL | SHIFT, letter('o')),
                k("Teams hand", "Ctrl+Shift+K", CTRL | SHIFT, letter('k')), k("Zoom mic", "Alt+A", ALT, letter('a')), k("Zoom camera", "Alt+V", ALT, letter('v')),
                k("Zoom share", "Alt+S", ALT, letter('s')), k("Meet mic", "Ctrl+D", CTRL, letter('d')), k("Meet camera", "Ctrl+E", CTRL, letter('e')),
                k("Meet hand", "Ctrl+Alt+H", CTRL | ALT, letter('h')), k("Teams leave", "Ctrl+Shift+H", CTRL | SHIFT, letter('h')),
                k("Zoom leave", "Alt+Q", ALT, letter('q')), k("Push to talk", "Space", 0, 0x2C)}});
  p.push_back({"Desktop", 0xF08A24,
               {k("Copy", "Ctrl+C", CTRL, letter('c')), k("Paste", "Ctrl+V", CTRL, letter('v')), k("Undo", "Ctrl+Z", CTRL, letter('z')),
                k("Show desktop", "Win+D", GUI, letter('d')), k("Lock PC", "Win+L", GUI, letter('l')), k("Snip", "Win+Shift+S", GUI | SHIFT, letter('s')),
                k("Switch app", "Alt+Tab", ALT, 0x2B), k("Task view", "Win+Tab", GUI, 0x2B), k("Explorer", "Win+E", GUI, letter('e')),
                k("Task Manager", "Ctrl+Shift+Esc", CTRL | SHIFT, 0x29), k("New tab", "Ctrl+T", CTRL, letter('t')), k("Close tab", "Ctrl+W", CTRL, letter('w'))}});
  Page obs{"OBS", 0x8E5BD8, {}};
  for (int i = 13; i <= 24; i++) {
    char l[8];
    snprintf(l, sizeof(l), "F%d", i);
    obs.keys.push_back(k(l, "set in OBS hotkeys", 0, 0x68 + i - 13));
  }
  p.push_back(obs);
  return p;
}

const char *EXAMPLE =
    "# StreamPad keys: one page, [Name] and then up to 12 lines:  Label | keys\n"
    "# Keys: ctrl shift alt win + a-z 0-9 f1-f24 enter esc tab space backspace delete home end\n"
    "# pgup pgdn up down left right printscreen - =   Media: playpause next prev stop mute volup voldown calc browser mail\n"
    "[My keys]\n"
    "Save | ctrl+s\nFind | ctrl+f\nReopen tab | ctrl+shift+t\nZoom in | ctrl+=\nZoom out | ctrl+-\nRefresh | f5\n"
    "Bold | ctrl+b\nSelect all | ctrl+a\nRedo | ctrl+y\nEmoji | win+.\nSettings | win+i\nPlay | playpause\n";

void loadCustom(std::vector<Page> &pages, bool &created) {
  char path[200];
  fsx::join(path, sizeof(path), fsx::root(), "streampad.txt");
  FILE *f = fopen(path, "rb");
  created = false;
  if (!f) {
    if (!fsx::isDir(fsx::root())) return;
    f = fopen(path, "wb");
    if (!f) return;
    fputs(EXAMPLE, f);
    fclose(f);
    created = true;
    f = fopen(path, "rb");
    if (!f) return;
  }
  char line[160];
  Page *cur = nullptr;
  static const uint32_t COLORS[] = {0xE0383C, 0x5ED0F0, 0xF5D33B, 0xE868B8};
  int nPages = 0;
  while (fgets(line, sizeof(line), f)) {
    char *p = line;
    while (*p == ' ' || *p == '\t') p++;
    char *e = p + strlen(p);
    while (e > p && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ')) *--e = 0;
    if (!*p || *p == '#') continue;
    if (*p == '[') {
      if (nPages >= 1) break;   // one own page (the tabs must fit)
      char *close = strchr(p, ']');
      if (close) *close = 0;
      pages.push_back({p + 1, COLORS[nPages % 4], {}});
      cur = &pages.back();
      nPages++;
      continue;
    }
    char *bar = strchr(p, '|');
    if (!bar || !cur || cur->keys.size() >= 12) continue;
    *bar = 0;
    std::string label = p, combo = bar + 1;
    while (!label.empty() && label.back() == ' ') label.pop_back();
    while (!combo.empty() && combo[0] == ' ') combo.erase(0, 1);
    Key key;
    if (!parseCombo(combo.c_str(), key)) continue;
    key.label = label;
    key.hint = combo;
    cur->keys.push_back(key);
  }
  fclose(f);
}
}  // namespace streampad
using namespace streampad;

class StreamPadApp : public App {
  std::vector<Page> pages;
  int page = 0, down = -1, tabDown = -1;
  bool wasConnected = false, nudge = false;
  uint32_t lastSent = 0;

  int cols() const { return 3; }
  Rect tabRect(int i) const {
    int n = pages.size(), w = (clientW() - 12) / (n ? n : 1);
    return Rect(6 + i * w, 40, w - (i < n - 1 ? 4 : 0), 30);
  }
  Rect keyRect(int i) const {
    int gx = 6, gy = 76, gw = clientW() - 12, gh = clientH() - gy - 6;
    int cw = (gw - 2 * 6) / 3, ch = (gh - 3 * 6) / 4;
    return Rect(gx + (i % 3) * (cw + 6), gy + (i / 3) * (ch + 6), cw, ch);
  }

 public:
  void onOpen() override {
    blekbd::begin();
    pages = builtIn();
    bool created;
    loadCustom(pages, created);
    page = plat::getInt("padPage", 0);
    if (page >= (int)pages.size()) page = 0;
    wasConnected = blekbd::connected();
  }
  uint16_t tickInterval() override { return 300; }
  void onTick(uint32_t) override {
    bool c = blekbd::connected();
    if (c != wasConnected || blekbd::sent() != lastSent) {
      wasConnected = c;
      lastSent = blekbd::sent();
      nudge = false;
      invalidate(Rect(0, 0, clientW(), 36));
    }
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    int W = clientW();
    // status
    bool on = blekbd::connected();
    c.fillCircle(16, 19, 6, on ? hex565(0x3CC060) : nudge ? hex565(0xE04040) : cur.textDim);
    const char *st = on ? "Connected to the computer" : blekbd::started() ? "Pair \"RetroDesk\" in the computer's Bluetooth settings" : "Bluetooth is not available";
    c.textAligned(Rect(30, 6, W - 110, 28), st, on ? font_ui_b : font_ui, nudge ? hex565(0xC02020) : cur.text, ALIGN_LEFT);
    char n[24];
    snprintf(n, sizeof(n), "%u sent", (unsigned)blekbd::sent());
    c.textAligned(Rect(W - 100, 6, 92, 28), n, font_ui, cur.textDim, ALIGN_RIGHT);
    // tabs
    for (int i = 0; i < (int)pages.size(); i++) ui::button(c, tabRect(i), pages[i].name.c_str(), i == page || tabDown == i);
    // keys
    const Page &p = pages[page];
    uint16_t stripe = hex565(p.color);
    for (int i = 0; i < 12; i++) {
      Rect r = keyRect(i);
      if (!s.overlaps(r)) continue;
      if (i >= (int)p.keys.size()) {
        if (theme::cur.flat) c.fillRoundRect(r.x, r.y, r.w, r.h, 8, cur.shadow);
        else ui::bevel(c, r, false, false);
        continue;
      }
      const Key &k = p.keys[i];
      bool pr = down == i;
      ui::button(c, r, "", pr, true);
      int d = pr && !theme::cur.flat ? 1 : 0;
      c.fillRect(r.x + 4 + d, r.y + 4 + d, r.w - 8, 4, stripe);
      c.textAligned(Rect(r.x + 4 + d, r.y + 10 + d, r.w - 8, r.h / 2 - 2), k.label.c_str(), font_ui_b, cur.text);
      c.textAligned(Rect(r.x + 4 + d, r.y + r.h / 2 + 4 + d, r.w - 8, r.h / 2 - 10), k.hint.c_str(), font_ui, cur.textDim);
    }
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    if (e.type == EV_DOWN && e.button == BTN_LEFT) {
      for (int i = 0; i < (int)pages.size(); i++)
        if (tabRect(i).contains(x, y)) {
          page = i;
          plat::setInt("padPage", page);
          invalidate();
          return;
        }
      const Page &p = pages[page];
      for (int i = 0; i < (int)p.keys.size(); i++)
        if (keyRect(i).contains(x, y)) {
          down = i;
          invalidate(keyRect(i));
          const Key &k = p.keys[i];
          if (!blekbd::connected()) {   // tell the user why nothing happens
            nudge = true;
            invalidate(Rect(0, 0, clientW(), 36));
          } else if (k.media)
            blekbd::media(k.usage);
          else
            blekbd::key(k.mods, (uint8_t)k.usage);
          return;
        }
    }
    if (e.type == EV_UP && down >= 0) {
      invalidate(keyRect(down));
      down = -1;
    }
  }
};

App *create_streampad() { return new StreamPadApp(); }
