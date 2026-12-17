// RetroDesk – Internet Radio: MP3 streams with the song title (ICY metadata).
// Tabs: Favourites (the file radio.txt on the SD card, "Name | address" per line), Poland and World
// (most listened MP3 stations from the free radio-browser.info directory) and Search (by name).
// The star adds or removes the playing station from the favourites. Playback goes on while the
// window is minimized; closing the window stops the radio.
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/window/dialogs.h"
#include "../../core/audio/player.h"
#include "../../core/audio/sound.h"
#include "../../core/system/fs.h"
#include "../../core/system/net.h"
#include "../../core/system/netio.h"
#include "../../core/system/platform.h"
#include "../../core/ui/listview.h"
#include "../music/deck.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <string.h>
#include <string>
#include <vector>

using theme::cur;

namespace radiodir {
struct Station {
  std::string name, url, info;   // info: "128 kbps · PL"
};

const char *DEFAULT_FAVS =
    "# RetroDesk Internet Radio – favourite stations, one per line:  Name | stream address\n"
    "# Only MP3 streams play (not AAC). Find more in the Poland, World and Search tabs and tap the star.\n"
    "Radio Nowy Świat | https://stream.nowyswiat.online/mp3\n"
    "SomaFM Groove Salad | http://ice1.somafm.com/groovesalad-128-mp3\n"
    "SomaFM Secret Agent | http://ice1.somafm.com/secretagent-128-mp3\n"
    "SomaFM Underground 80s | http://ice1.somafm.com/u80s-128-mp3\n"
    "SomaFM DEF CON Radio | http://ice1.somafm.com/defcon-128-mp3\n";

void trim(std::string &s) {
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.pop_back();
  size_t i = 0;
  while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) i++;
  s.erase(0, i);
}

void parseFavs(const char *text, std::vector<Station> &out) {
  out.clear();
  const char *p = text;
  while (*p) {
    const char *e = strchr(p, '\n');
    std::string line(p, e ? e - p : strlen(p));
    p = e ? e + 1 : p + strlen(p);
    trim(line);
    if (line.empty() || line[0] == '#') continue;
    size_t bar = line.find('|');
    Station s;
    if (bar == std::string::npos) s.url = line;
    else s.name = line.substr(0, bar), s.url = line.substr(bar + 1);
    trim(s.name);
    trim(s.url);
    if (s.url.compare(0, 4, "http")) continue;
    if (s.name.empty()) s.name = s.url;
    out.push_back(s);
  }
}

std::string favPath() {
  char p[200];
  fsx::join(p, sizeof(p), fsx::root(), "radio.txt");
  return p;
}

// ---- radio-browser.info directory (downloaded in a background task) --------------------------------
struct Directory {
  volatile int state = 0;   // 0 nothing, 1 loading, 2 done, 3 failed
  std::vector<Station> res;
  char err[64] = "";
  char query[300] = "";
  int tab = -1;             // which tab asked
} D;

void jsonString(const char *obj, const char *key, char *out, int n) {
  out[0] = 0;
  char k[32];
  snprintf(k, sizeof(k), "\"%s\":", key);
  const char *p = strstr(obj, k);
  if (!p) return;
  p += strlen(k);
  while (*p == ' ') p++;
  if (*p != '"') {   // a number
    int i = 0;
    while (*p && *p != ',' && *p != '}' && i < n - 1) out[i++] = *p++;
    out[i] = 0;
    return;
  }
  p++;
  char *o = out, *end = out + n - 1;
  while (*p && *p != '"' && o < end) {
    if (*p == '\\' && p[1]) {
      p++;
      if (*p == 'u' && p[1] && p[2] && p[3] && p[4]) {
        char h[5] = {p[1], p[2], p[3], p[4], 0};
        unsigned cp = strtoul(h, nullptr, 16);
        p += 5;
        if (cp < 0x80) *o++ = (char)cp;
        else if (cp < 0x800 && o + 1 < end) *o++ = (char)(0xC0 | cp >> 6), *o++ = (char)(0x80 | (cp & 0x3F));
        else if (o + 2 < end) *o++ = (char)(0xE0 | cp >> 12), *o++ = (char)(0x80 | ((cp >> 6) & 0x3F)), *o++ = (char)(0x80 | (cp & 0x3F));
        continue;
      }
      *o++ = *p == 'n' ? ' ' : *p == 't' ? ' ' : *p;
      p++;
      continue;
    }
    *o++ = *p++;
  }
  *o = 0;
}

void addResult(const char *obj, std::vector<Station> &out) {
  char name[64], url[220], br[12], cc[8], codec[12];
  jsonString(obj, "name", name, sizeof(name));
  jsonString(obj, "url_resolved", url, sizeof(url));
  if (!url[0]) jsonString(obj, "url", url, sizeof(url));
  jsonString(obj, "bitrate", br, sizeof(br));
  jsonString(obj, "countrycode", cc, sizeof(cc));
  jsonString(obj, "codec", codec, sizeof(codec));
  if (!url[0] || strncmp(url, "http", 4) || strstr(url, ".m3u8")) return;
  if (codec[0] && strcasecmp(codec, "MP3")) return;
  Station s;
  s.name = name;
  trim(s.name);
  if (s.name.empty()) s.name = url;
  s.url = url;
  char info[32];
  int kb = atoi(br);
  snprintf(info, sizeof(info), "%s%s%s", kb ? (std::to_string(kb) + " kbps").c_str() : "", kb && cc[0] ? "  " : "", cc);
  s.info = info;
  for (auto &o : out)
    if (o.name == s.name) return;   // the directory lists some stations several times
  out.push_back(s);
}

void dirTask(void *) {
  static const char *MIRRORS[] = {"https://de1.api.radio-browser.info", "https://nl1.api.radio-browser.info", "https://at1.api.radio-browser.info"};
  std::vector<Station> res;
  char err[64] = "";
  bool ok = false;
  for (const char *m : MIRRORS) {
    std::string url = std::string(m) + D.query;
    netio::Info ni;
    netio::Conn *c = netio::open(url.c_str(), ni, false);
    if (!c) {
      snprintf(err, sizeof(err), "%s", ni.error[0] ? ni.error : "Directory not reachable");
      continue;
    }
    // Read the JSON array and cut it into objects; the interesting fields are near the start of each.
    static const int OBJ = 3072;
    char *obj = (char *)malloc(OBJ + 1);
    uint8_t chunk[512];
    int depth = 0, len = 0;
    bool inStr = false, esc = false;
    uint32_t t0 = plat::millis();
    for (;;) {
      int n = netio::read(c, chunk, sizeof(chunk), 3000);
      if (n <= 0 || plat::millis() - t0 > 20000) break;
      for (int i = 0; i < n && obj; i++) {
        char ch = (char)chunk[i];
        if (depth >= 2 && len < OBJ) obj[len++] = ch;
        if (inStr) {
          if (esc) esc = false;
          else if (ch == '\\') esc = true;
          else if (ch == '"') inStr = false;
          continue;
        }
        if (ch == '"') inStr = true;
        else if (ch == '[' || ch == '{') {
          depth++;
          if (depth == 2) len = 0, obj[len++] = ch;
        } else if (ch == ']' || ch == '}') {
          depth--;
          if (depth == 1) {
            obj[len] = 0;
            if (res.size() < 60) addResult(obj, res);
          }
        }
      }
    }
    free(obj);
    netio::close(c);
    ok = true;
    break;
  }
  D.res.swap(res);
  snprintf(D.err, sizeof(D.err), "%s", ok ? "" : err);
  D.state = ok ? 2 : 3;
}

bool dirStart(int tab, const char *query) {
  if (D.state == 1) return false;
  D.tab = tab;
  snprintf(D.query, sizeof(D.query), "%s", query);
  D.state = 1;
  if (!plat::startTask(dirTask, nullptr, 14336, 2, "radiodir")) dirTask(nullptr);   // simulator: right away
  return true;
}

void urlEncode(const char *s, char *out, int n) {
  int o = 0;
  for (; *s && o < n - 4; s++) {
    unsigned char ch = *s;
    if (isalnum(ch) || ch == '-' || ch == '_' || ch == '.') out[o++] = ch;
    else o += snprintf(out + o, n - o, "%%%02X", ch);
  }
  out[o] = 0;
}
}  // namespace radiodir
using namespace radiodir;

class RadioApp : public App {
  enum Tab { T_FAV, T_PL, T_WORLD, T_SEARCH, T_COUNT };
  int tab = T_FAV;
  std::vector<Station> favs, found[T_COUNT];
  bool loaded[T_COUNT] = {};
  bool favSaved = true;   // false without an SD card
  char searchText[64] = "";
  ListView list;
  player::Info pi;
  uint32_t lastChg = 0;
  int vuL = 0, vuR = 0, down = -1;
  bool volDrag = false;
  enum { B_PLAY, B_STAR, B_COUNT };

  Rect lcdRect() const { return Rect(6, 6, clientW() - 12, 98); }
  Rect btn(int i) const { return i == B_PLAY ? Rect(6, 110, 56, 38) : Rect(66, 110, 46, 38); }
  Rect volRect() const { return Rect(146, 114, clientW() - 152, 30); }
  Rect tabRect(int i) const {
    int w = (clientW() - 12) / T_COUNT;
    return Rect(6 + i * w, 154, w - (i < T_COUNT - 1 ? 4 : 0), 30);
  }
  std::vector<Station> &rows() { return tab == T_FAV ? favs : found[tab]; }

  void loadFavs() {
    std::string p = favPath();
    FILE *f = fopen(p.c_str(), "rb");
    if (!f) {   // first start: write the default list (if there is a card)
      f = fopen(p.c_str(), "wb");
      favSaved = f != nullptr;
      if (f) fputs(DEFAULT_FAVS, f), fclose(f);
      parseFavs(DEFAULT_FAVS, favs);
      return;
    }
    std::string text;
    char b[256];
    size_t n;
    while ((n = fread(b, 1, sizeof(b), f)) > 0 && text.size() < 16384) text.append(b, n);
    fclose(f);
    parseFavs(text.c_str(), favs);
  }
  void saveFavs() {
    FILE *f = fopen(favPath().c_str(), "wb");
    favSaved = f != nullptr;
    if (!f) return;
    fputs("# RetroDesk Internet Radio – favourite stations, one per line:  Name | stream address\n", f);
    for (auto &s : favs) fprintf(f, "%s | %s\n", s.name.c_str(), s.url.c_str());
    fclose(f);
  }
  int favIndex(const char *url) const {
    for (size_t i = 0; i < favs.size(); i++)
      if (favs[i].url == url) return i;
    return -1;
  }

  void showTab(int t) {
    tab = t;
    list.scroll = 0;
    list.sel = -1;
    if (t == T_PL && !loaded[T_PL] && D.state != 1)
      dirStart(T_PL, "/json/stations/search?countrycode=PL&codec=MP3&hidebroken=true&order=clickcount&reverse=true&limit=50");
    else if (t == T_WORLD && !loaded[T_WORLD] && D.state != 1)
      dirStart(T_WORLD, "/json/stations/search?codec=MP3&hidebroken=true&order=clickcount&reverse=true&limit=50");
    else if (t == T_SEARCH && !searchText[0])
      askSearch();
    collect();
    invalidate();
  }
  void askSearch() {
    dialogs::prompt("Search stations", "Station name:", searchText, [this](const char *txt) {
      if (!txt || !txt[0]) return;
      snprintf(searchText, sizeof(searchText), "%s", txt);
      char enc[160], q[300];
      urlEncode(txt, enc, sizeof(enc));
      snprintf(q, sizeof(q), "/json/stations/search?name=%s&codec=MP3&hidebroken=true&order=clickcount&reverse=true&limit=50", enc);
      found[T_SEARCH].clear();
      loaded[T_SEARCH] = false;
      dirStart(T_SEARCH, q);
      collect();
      invalidate();
    });
  }
  // take finished directory results
  int errTab = -1;
  void collect() {
    if (D.state == 2 || D.state == 3) {
      int t = D.tab;
      if (t >= 0 && t < T_COUNT) {
        if (D.state == 2) {
          found[t].swap(D.res);
          loaded[t] = true;
          if (errTab == t) errTab = -1;
        } else {
          loaded[t] = false;
          errTab = t;
        }
      }
      D.state = 0;
    }
    list.count = rows().size();
    list.clamp();
  }

  void play(const Station &s) {
    player::playUrl(s.url.c_str(), s.name.c_str());
    plat::setStr("radioUrl", s.url.c_str());
    plat::setStr("radioName", s.name.c_str());
  }

  const char *statusText(char *b, int n) const {
    switch (pi.state) {
      case player::CONNECTING: return "Connecting…";
      case player::BUFFERING: {
        int pct = pi.refillPct ? pi.bufferPct * 100 / pi.refillPct : 0;
        snprintf(b, n, "Buffering %d%%", pct > 100 ? 100 : pct);
        return b;
      }
      case player::PLAYING:
        if (pi.dropouts) snprintf(b, n, "%d kbps  buf %d%%  net %d", pi.bitrate, pi.bufferPct, pi.netKbps);
        else snprintf(b, n, "%d kbps  %d kHz  %s", pi.bitrate, pi.sampleRate / 1000, pi.channels == 2 ? "stereo" : "mono");
        return b;
      case player::PAUSED: return "Stopped";
      case player::FAILED: return pi.error;
      default: return "";
    }
  }

 public:
  void onOpen() override {
    loadFavs();
    list.rowH = 32;
    collect();
    player::info(pi);
  }
  bool onClose() override {
    if (player::kind() == player::RADIO) player::stop();
    return true;
  }

  uint16_t tickInterval() override { return 120; }
  void onTick(uint32_t) override {
    if (D.state == 2 || D.state == 3) {
      bool mine = D.tab == tab;
      collect();
      if (mine) invalidate();
      // another tab was opened while a list was loading: load that one now
      if ((tab == T_PL || tab == T_WORLD) && !loaded[tab] && errTab != tab) showTab(tab);
    }
    uint32_t c = player::changes();
    bool playing = pi.kind == player::RADIO && (pi.state == player::PLAYING || pi.state == player::BUFFERING || pi.state == player::CONNECTING);
    player::info(pi);
    if (c != lastChg) {
      lastChg = c;
      invalidate();
      return;
    }
    if (playing) {
      int l, r;
      player::levels(l, r);
      vuL = l > vuL ? l : vuL * 6 / 10;
      vuR = r > vuR ? r : vuR * 6 / 10;
      invalidate(lcdRect());
    } else if (vuL || vuR) {
      vuL = vuR = 0;
      invalidate(lcdRect());
    }
    if (D.state == 1) invalidate(list.r);   // "Loading…" animation
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    uint32_t now = plat::millis();
    bool mine = pi.kind == player::RADIO && pi.state != player::IDLE;
    // LCD
    Rect L = lcdRect();
    if (s.overlaps(L)) {
      deck::lcd(c, L);
      char last[64];
      plat::getStr("radioName", last, sizeof(last), "");
      const char *st = mine ? pi.station : last[0] ? last : "Internet Radio";
      deck::marquee(c, Rect(L.x + 14, L.y + 8, L.w - 28, 28), st, font_ui_b, mine ? deck::lcdOn() : deck::lcdMid(), now);
      const char *song = !snd::available() ? "This board has no speaker" : mine && pi.title[0] ? pi.title : mine ? "" : net::state() == net::CONNECTED ? "Pick a station below" : "Connect to Wi-Fi first (System › Wi-Fi)";
      deck::marquee(c, Rect(L.x + 14, L.y + 38, L.w - 28, 26), song, font_ui, deck::lcdOn(), now);
      char b[64];
      const char *stx = mine ? statusText(b, sizeof(b)) : "";
      c.textAligned(Rect(L.x + 14, L.y + 66, L.w - 200, 24), stx, font_ui, pi.state == player::FAILED ? hex565(0xF07070) : deck::lcdMid(), ALIGN_LEFT);
      if (mine && pi.state == player::BUFFERING) {
        int pct = pi.refillPct ? pi.bufferPct * 100 / pi.refillPct : 0;
        pct = pct > 100 ? 100 : pct;
        Rect pb(L.right() - 172, L.y + 72, 158, 12);
        c.rect(pb, deck::lcdMid());
        c.fillRect(pb.x + 2, pb.y + 2, (pb.w - 4) * pct / 100, pb.h - 4, deck::lcdOn());
      } else
        deck::vu(c, Rect(L.right() - 172, L.y + 68, 158, 22), vuL, vuR);
    }
    // controls
    bool active = mine && pi.state != player::FAILED && pi.state != player::PAUSED;
    deck::glyphButton(c, btn(B_PLAY), active ? deck::G_STOP : deck::G_PLAY, down == B_PLAY);
    bool isFav = mine && favIndex(pi.source) >= 0;
    deck::glyphButton(c, btn(B_STAR), isFav ? deck::G_STAR : deck::G_STAR_EMPTY, down == B_STAR, false, mine);
    Rect vr = volRect();
    deck::glyph(c, vr.x - 14, vr.y + vr.h / 2, deck::G_SPEAKER, cur.text);
    deck::bar(c, vr, snd::volume() * 10);
    // tabs
    static const char *TABS[] = {"Favourites", "Poland", "World", "Search"};
    for (int i = 0; i < T_COUNT; i++) ui::button(c, tabRect(i), TABS[i], i == tab, true, false);
    // list
    list.r = Rect(6, 188, clientW() - 12, clientH() - 194);
    if (s.overlaps(list.r)) {
      std::vector<Station> &rs = rows();
      list.count = rs.size();
      list.draw(c, [&](Canvas &cv, const Rect &r, int i, bool hl) {
        const Station &st = rs[i];
        bool on = mine && st.url == pi.source;
        uint16_t fg = hl ? cur.selectText : on ? cur.accent : cur.text;
        if (on) deck::glyph(cv, r.x + 14, r.y + r.h / 2, deck::G_PLAY, fg);
        else if (tab != T_FAV && favIndex(st.url.c_str()) >= 0) deck::glyph(cv, r.x + 14, r.y + r.h / 2, deck::G_STAR, hl ? cur.selectText : cur.textDim);
        else cv.icon(r.x + 4, r.y + 4, ICON_RADIO, 2);
        int iw = Canvas::textWidth(st.info.c_str(), font_ui);
        Rect o = cv.clip();
        cv.setClip(o.intersect(Rect(cv.originX() + r.x + 34, cv.originY() + r.y, r.w - 46 - iw, r.h)));
        cv.textAligned(Rect(r.x + 34, r.y, 1000, r.h), st.name.c_str(), on ? font_ui_b : font_ui, fg, ALIGN_LEFT);
        cv.setClip(o);
        cv.textAligned(Rect(r.x, r.y, r.w - 6, r.h), st.info.c_str(), font_ui, hl ? cur.selectText : cur.textDim, ALIGN_RIGHT);
      });
      const char *msg = nullptr;
      char m[160];
      if (D.state == 1 && D.tab == tab) {
        static const char *dots[] = {"", ".", "..", "..."};
        snprintf(m, sizeof(m), "Loading stations%s", dots[(now / 400) % 4]);
        msg = m;
      } else if (rs.empty()) {
        if (tab == T_FAV) msg = "No favourites yet: play a station and tap the star.";
        else if (net::state() != net::CONNECTED) msg = "Connect to Wi-Fi to see stations.";
        else if (tab == T_SEARCH) msg = searchText[0] ? "Nothing found. Tap Search to try another name." : "Tap Search and type a station name.";
        else if (errTab == tab && D.err[0]) snprintf(m, sizeof(m), "Could not load the list: %s. Tap the tab to retry.", D.err), msg = m;
      }
      if (msg) c.textWrap(Rect(list.r.x + 16, list.r.y + 30, list.r.w - 32, 80), msg, font_ui, cur.textDim);
      if (tab == T_FAV && !favSaved && !rs.empty())
        c.textAligned(Rect(list.r.x, list.r.bottom() - 26, list.r.w - 8, 22), "No SD card: favourites are not saved", font_ui, cur.textDim, ALIGN_RIGHT);
    }
  }

  void press(int b) {
    if (b == B_PLAY) {
      bool mine = pi.kind == player::RADIO && pi.state != player::IDLE;
      bool active = mine && pi.state != player::FAILED && pi.state != player::PAUSED;
      if (active) player::stop();
      else if (mine && pi.source[0]) player::playUrl(pi.source, pi.station);
      else {
        char u[200], n[64];
        plat::getStr("radioUrl", u, sizeof(u), "");
        plat::getStr("radioName", n, sizeof(n), "");
        if (u[0]) player::playUrl(u, n);
        else if (!favs.empty()) play(favs[0]);
      }
    } else if (b == B_STAR) {
      if (pi.kind != player::RADIO || !pi.source[0]) return;
      int i = favIndex(pi.source);
      if (i >= 0) favs.erase(favs.begin() + i);
      else {
        Station s;
        s.name = pi.station;
        s.url = pi.source;
        for (auto &f : found)
          for (auto &x : f)
            if (x.url == s.url) s.info = x.info;
        favs.push_back(s);
      }
      saveFavs();
      if (tab == T_FAV) list.count = favs.size(), list.clamp();
    }
  }

  void onMouse(const InputEvent &e, int x, int y) override {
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
    if (e.type == EV_DOWN && e.button == BTN_LEFT) {
      for (int i = 0; i < T_COUNT; i++)
        if (tabRect(i).contains(x, y)) {
          if (i == tab && i == T_SEARCH) askSearch();
          else if (i == tab && i != T_FAV && !loaded[i]) errTab = -1, showTab(i);
          else if (i != tab) showTab(i);
          return;
        }
    }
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
    if (tapped >= 0 && tapped < (int)rows().size()) {
      list.sel = tapped;
      play(rows()[tapped]);
      redraw = true;
    }
    if (redraw) invalidate(list.r);
  }
};

App *create_radio() { return new RadioApp(); }
