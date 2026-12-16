// RetroDesk – About window
#include "../../core/window/app.h"
#include "../../core/system/platform.h"
#include "../../config/version.h"

class AboutApp : public App {
  bool down = false;
  Rect ok() const { return Rect(clientW() - 112, clientH() - 44, 100, 34); }

 public:
  void onDraw(Canvas &c, const Rect &s) override {
    using theme::cur;
    c.fillRect(s, cur.face);
    c.icon(18, 18, ICON_LOGO, 6);
    c.text(110, 14, "RetroDesk", font_big, cur.text);
    c.text(112, 54, "Version " RD_VERSION " – " RD_VERSION_NOTE, font_ui, cur.textDim);
    c.text(112, 78, "by Maciej Rogacki", font_ui, cur.text);
    ui::separator(c, 14, 112, s.w - 28);
    c.text(18, 122, plat::boardName(), font_ui, cur.text);
    c.text(18, 146, plat::displayName(), font_ui, cur.textDim);
    c.text(18, 176, "Fonts: Inter, VT323, Silkscreen (SIL OFL)", font_ui, cur.textDim);
    c.text(18, 200, "Libraries: NimBLE-Arduino, XPowersLib", font_ui, cur.textDim);
    ui::button(c, ok(), "OK", down, true, true);
  }
  void onMouse(const InputEvent &e, int x, int y) override {
    bool in = ok().contains(x, y);
    if (e.type == EV_DOWN && in) down = true;
    if (e.type == EV_UP) {
      bool fire = down && in;
      down = false;
      if (fire) {
        close();
        return;
      }
    }
    invalidate(ok());
  }
};

App *create_about() { return new AboutApp(); }
