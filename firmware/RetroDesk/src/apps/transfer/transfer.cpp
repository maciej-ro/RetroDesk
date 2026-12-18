// RetroDesk – Wi-Fi Transfer: turns on the web panel and shows its address and code. On the
// computer, open the address in a browser to copy files to and from the SD card or to install a
// firmware file. The server runs while this window is open (also minimized).
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/system/fs.h"
#include "../../core/system/net.h"
#include "../../core/system/webpanel.h"
#include "../../core/ui/bigtext.h"
#include "../music/deck.h"
#include <stdio.h>
#include <string.h>

using theme::cur;

class TransferApp : public App {
  webpanel::Stats ws = {};
  bool down = false;
  bool userOff = false;   // turned off with the button: do not switch on again by itself
  uint32_t lastReq = 0;

  Rect btnRect() const { return Rect(clientW() - 126, clientH() - 42, 118, 34); }

  void startServer() {
    if (net::state() == net::CONNECTED) webpanel::start();
  }

 public:
  void onOpen() override { startServer(); }
  bool onClose() override {
    webpanel::stop();
    return true;
  }
  uint16_t tickInterval() override { return 250; }
  void onTick(uint32_t) override {
    if (!webpanel::running() && net::state() == net::CONNECTED && !userOff) startServer();
    webpanel::Stats n;
    webpanel::stats(n);
    bool changed = n.requests != ws.requests || n.done != ws.done || strcmp(n.last, ws.last) || strcmp(n.transfer, ws.transfer) || n.restarting != ws.restarting;
    ws = n;
    if (changed) invalidate();
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    int W = clientW();
    if (net::state() != net::CONNECTED) {
      c.icon(16, 16, ICON_WIFI, 3);
      c.textWrap(Rect(64, 18, W - 80, 80), "Connect to Wi-Fi first (System > Wi-Fi). Then open Wi-Fi Transfer again.", font_ui, cur.text);
      return;
    }
    if (!webpanel::running()) {
      c.textWrap(Rect(16, 18, W - 32, 60), "The transfer server is off.", font_ui, cur.text);
      ui::button(c, btnRect(), "Turn on", down, true, true);
      return;
    }
    c.textAligned(Rect(14, 8, W - 28, 22), "In a browser on your computer, open:", font_ui, cur.text, ALIGN_LEFT);
    // address on an LCD strip
    Rect L(10, 32, W - 20, 54);
    deck::lcd(c, L);
    const char *a = webpanel::address();
    const char *shown = strncmp(a, "http://", 7) ? a : a + 7;
    char host[48];
    snprintf(host, sizeof(host), "%s", shown);
    if (host[0] && host[strlen(host) - 1] == '/') host[strlen(host) - 1] = 0;
    big::Rot rot(c, 4096, 0);
    int sc = big::textWidth(host, 4) <= L.w - 24 ? 4 : 3;
    big::text(rot, L.x + (L.w - big::textWidth(host, sc)) / 2, L.y + (L.h - 7 * sc) / 2, host, sc, deck::lcdOn());
    c.textAligned(Rect(14, 90, W - 28, 20), "or http://retrodesk.local (on most computers)", font_ui, cur.textDim, ALIGN_LEFT);
    // code
    c.textAligned(Rect(14, 120, 120, 40), "Code:", font_ui_b, cur.text, ALIGN_LEFT);
    Rect C(90, 116, 200, 48);
    deck::lcd(c, C);
    big::digits(rot, C.x + 14, C.y + 7, webpanel::code(), 34, deck::lcdOn(), 0xFFFF);
    c.textWrap(Rect(300, 118, W - 310, 48), "New code each time", font_ui, cur.textDim);
    // activity
    Rect A(10, 176, W - 20, clientH() - 226);
    ui::field(c, A);
    if (ws.restarting)
      c.textAligned(Rect(A.x + 10, A.y + 8, A.w - 20, 22), "Update installed – restarting…", font_ui_b, cur.accent, ALIGN_LEFT);
    else if (ws.transfer[0]) {
      char t[96];
      snprintf(t, sizeof(t), "%s %s", ws.firmware ? "Installing" : "Copying", ws.transfer);
      c.textAligned(Rect(A.x + 10, A.y + 8, A.w - 20, 22), t, font_ui_b, cur.text, ALIGN_LEFT);
      int pm = ws.total ? (int)((uint64_t)ws.done * 1000 / ws.total) : 0;
      deck::bar(c, Rect(A.x + 4, A.y + 32, A.w - 8, 20), pm > 1000 ? 1000 : pm, false);
      char d[48], a1[16], a2[16];
      fsx::sizeText(ws.done, a1, sizeof(a1));
      fsx::sizeText(ws.total, a2, sizeof(a2));
      snprintf(d, sizeof(d), "%s of %s", a1, a2);
      c.textAligned(Rect(A.x + 10, A.y + 54, A.w - 20, 20), d, font_ui, cur.textDim, ALIGN_LEFT);
    } else
      c.textAligned(Rect(A.x + 10, A.y + 8, A.w - 20, 22), ws.last, font_ui, cur.text, ALIGN_LEFT);
    char r[32];
    snprintf(r, sizeof(r), "%u requests", (unsigned)ws.requests);
    c.textAligned(Rect(14, clientH() - 42, 200, 34), r, font_ui, cur.textDim, ALIGN_LEFT);
    ui::button(c, btnRect(), "Turn off", down);
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    Rect b = btnRect();
    if (e.type == EV_DOWN && e.button == BTN_LEFT && b.contains(x, y)) {
      down = true;
      invalidate(b);
    } else if (e.type == EV_UP && down) {
      down = false;
      if (b.contains(x, y)) {
        if (webpanel::running()) {
          webpanel::stop();
          userOff = true;
        } else {
          userOff = false;
          webpanel::start();
        }
      }
      invalidate();
    }
  }
};

App *create_transfer() { return new TransferApp(); }
