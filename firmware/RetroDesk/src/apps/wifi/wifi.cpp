// RetroDesk – Wi-Fi: scan, connect (password with the on-screen keyboard), disconnect, forget.
// The network is remembered and RetroDesk connects to it at start-up; the clock is then set
// from the internet (NTP) and stored in the RTC.
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/window/dialogs.h"
#include "../../core/system/net.h"
#include <stdio.h>
#include <string.h>

using theme::cur;

static void drawBars(Canvas &c, int x, int y, int rssi, uint16_t on, uint16_t off) {
  int level = rssi >= -55 ? 4 : rssi >= -65 ? 3 : rssi >= -75 ? 2 : rssi >= -85 ? 1 : 0;
  for (int i = 0; i < 4; i++) c.fillRect(x + i * 6, y + 14 - (i + 1) * 3 - 2, 4, (i + 1) * 3 + 2, i < level ? on : off);
}

class WifiApp : public App {
  enum { B_SCAN, B_DISCONNECT, B_FORGET, B_COUNT };
  int down = -1, sel = -1, scroll = 0;
  static const int ROW_H = 34;
  net::State lastState = net::OFF;

  Rect statusRect() const { return Rect(6, 6, clientW() - 12, 58); }
  Rect btn(int i) const {
    int w = (clientW() - 12 - 16) / 3;
    return Rect(6 + i * (w + 8), 70, w, 34);
  }
  Rect listRect() const { return Rect(6, 112, clientW() - 12, clientH() - 118); }
  int visible() const { return (listRect().h - 4) / ROW_H; }
  int maxScroll() const {
    int n = net::results().size();
    return n > visible() ? n - visible() : 0;
  }
  bool enabled(int b) const {
    if (b == B_SCAN) return !net::scanning();
    if (b == B_DISCONNECT) return net::state() == net::CONNECTED || net::state() == net::CONNECTING;
    return net::savedSsid()[0] != 0;
  }

  void join(int i) {
    const net::Ap &a = net::results()[i];
    char ssid[33];
    snprintf(ssid, sizeof(ssid), "%s", a.ssid);
    if (!a.secure) {
      net::connect(ssid, "");
      invalidate();
      return;
    }
    char label[80];
    snprintf(label, sizeof(label), "Password for %s:", ssid);
    dialogs::prompt("Wi-Fi password", label, "", [ssid](const char *pass) { net::connect(ssid, pass); }, true);
  }

 public:
  void onOpen() override {
    if (net::results().empty()) net::startScan();
  }
  uint16_t tickInterval() override { return 500; }
  void onTick(uint32_t) override {
    static bool wasScanning = false;
    bool sc = net::scanning();
    if (sc != wasScanning || net::state() != lastState || sc) invalidate();
    else invalidate(statusRect());   // signal strength / IP
    wasScanning = sc;
    if (net::state() == net::FAILED && lastState != net::FAILED)
      wm::message("Wi-Fi", "Could not connect. Check the password and try again.");
    lastState = net::state();
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    // Status
    Rect st = statusRect();
    ui::field(c, st);
    c.icon(st.x + 10, st.y + 11, ICON_WIFI, 3, net::state() != net::CONNECTED);
    char l1[80], l2[80] = "";
    switch (net::state()) {
      case net::CONNECTED:
        snprintf(l1, sizeof(l1), "Connected to %s", net::ssid());
        snprintf(l2, sizeof(l2), "IP %s · %d dBm%s", net::ip(), net::rssi(), net::timeSynced() ? " · clock set" : "");
        break;
      case net::CONNECTING: snprintf(l1, sizeof(l1), "Connecting to %s…", net::ssid()); break;
      case net::FAILED: snprintf(l1, sizeof(l1), "Could not connect to %s", net::ssid()); break;
      default:
        snprintf(l1, sizeof(l1), "Not connected");
        snprintf(l2, sizeof(l2), "Pick a network below");
    }
    c.text(st.x + 58, st.y + 7, l1, font_ui_b, cur.text);
    c.text(st.x + 58, st.y + 30, l2, font_ui, cur.textDim);
    // Buttons
    const char *labels[B_COUNT] = {net::scanning() ? "Scanning…" : "Scan", "Disconnect", "Forget"};
    for (int i = 0; i < B_COUNT; i++) ui::button(c, btn(i), labels[i], down == i, enabled(i));
    // Networks
    Rect l = listRect();
    ui::field(c, l);
    Rect old = c.clip();
    c.setClip(old.intersect(Rect(c.originX() + l.x + 2, c.originY() + l.y + 2, l.w - 4, l.h - 4)));
    const auto &aps = net::results();
    if (aps.empty()) c.textAligned(Rect(l.x, l.y + 16, l.w, 24), net::scanning() ? "Looking for networks…" : "No networks found", font_ui, cur.textDim);
    for (int i = scroll; i < (int)aps.size() && i <= scroll + visible(); i++) {
      Rect r(l.x + 2, l.y + 2 + (i - scroll) * ROW_H, l.w - 4, ROW_H);
      bool connected = net::state() == net::CONNECTED && !strcmp(aps[i].ssid, net::ssid());
      bool hl = i == sel;
      if (hl) {
        if (cur.flat) c.fillRoundRect(r.x, r.y, r.w, r.h, 6, cur.select);
        else c.fillRect(r, cur.select);
      }
      uint16_t fg = hl ? cur.selectText : cur.text;
      drawBars(c, r.x + 8, r.y + 9, aps[i].rssi, hl ? cur.selectText : cur.accent, hl ? theme::darken(cur.selectText, 120) : cur.light);
      if (aps[i].secure) c.icon(r.x + 40, r.y + 5, ICON_LOCK, 2);
      Rect o2 = c.clip();
      c.setClip(o2.intersect(Rect(c.originX() + r.x + 70, c.originY() + r.y, r.w - 170, r.h)));
      c.textAligned(Rect(r.x + 70, r.y, 1000, r.h), aps[i].ssid, connected ? font_ui_b : font_ui, fg, ALIGN_LEFT);
      c.setClip(o2);
      if (connected) c.textAligned(Rect(r.x, r.y, r.w - 10, r.h), "connected", font_ui, hl ? cur.selectText : cur.accent, ALIGN_RIGHT);
      else if (!strcmp(aps[i].ssid, net::savedSsid())) c.textAligned(Rect(r.x, r.y, r.w - 10, r.h), "saved", font_ui, hl ? cur.selectText : cur.textDim, ALIGN_RIGHT);
    }
    c.setClip(old);
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    int hit = -1;
    for (int i = 0; i < B_COUNT; i++)
      if (btn(i).contains(x, y)) hit = i;
    if (e.type == EV_DOWN && e.button == BTN_LEFT && hit >= 0 && enabled(hit)) {
      down = hit;
      invalidate(btn(hit));
      return;
    }
    if (down >= 0) {
      if (e.type == EV_UP) {
        int b = down;
        down = -1;
        invalidate();
        if (hit == b) {
          if (b == B_SCAN) net::startScan();
          else if (b == B_DISCONNECT) net::disconnect(false);
          else
            dialogs::confirm("Wi-Fi", "Forget the saved network? RetroDesk will not connect to it at start-up any more.", [](bool yes) {
              if (yes) net::disconnect(true);
            });
        }
      }
      return;
    }
    if (e.type == EV_WHEEL) {
      int ns = scroll - e.wheel * 2;
      scroll = ns < 0 ? 0 : ns > maxScroll() ? maxScroll() : ns;
      invalidate(listRect());
      return;
    }
    if (e.type == EV_DOWN && listRect().contains(x, y)) {
      int i = scroll + (y - listRect().y - 2) / ROW_H;
      if (i >= (int)net::results().size()) return;
      bool again = i == sel;
      sel = i;
      invalidate(listRect());
      if (again || e.button == BTN_LEFT) join(i);   // one click / tap connects
    }
  }
};

App *create_wifi() { return new WifiApp(); }
