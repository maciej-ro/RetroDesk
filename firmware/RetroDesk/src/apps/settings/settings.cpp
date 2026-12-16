// RetroDesk – Settings: theme (with custom colors), brightness, volume and desktop sounds,
// pointer speed, mouse pairing
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/system/platform.h"
#include "../../core/audio/sound.h"
#include <stdio.h>

static const uint32_t SWATCH[8] = {0x008080, 0x2F4F7F, 0x3A6B35, 0x6B2D5C, 0x8A4B20, 0x202020, 0x5A5A8A, 0xB08D57};

class SettingsApp : public App {
  int bright, volume, speed;
  int dragging = -1;   // which slider is being dragged
  bool forgetDown = false;

  // Layout
  Rect themeBox() const { return Rect(10, 6, clientW() - 20, 124); }
  Rect radioR(int i) const { return Rect(24 + i * 120, 32, 116, 24); }
  Rect swatch(int row, int i) const { return Rect(108 + i * 30, 64 + row * 30, 24, 24); }
  Rect screenBox() const { return Rect(10, 136, clientW() - 20, 124); }
  Rect slider(int i) const {   // 0 brightness, 1 volume, 2 speed
    if (i < 2) return Rect(130, 162 + i * 32, clientW() - 150, 24);
    return Rect(130, 292, clientW() - 150, 24);
  }
  Rect soundsBox() const { return Rect(24, 226, 190, 26); }   // "Desktop sounds" checkbox
  Rect mouseBox() const { return Rect(10, 266, clientW() - 20, clientH() - 272); }
  Rect forgetBtn() const { return Rect(clientW() - 160, clientH() - 44, 140, 32); }

  void setValue(int i, int x) {
    Rect r = slider(i);
    if (i == 0) {
      bright = ui::sliderValue(r, x, 5, 100);
      plat::setBrightness(bright);
    } else if (i == 1) {
      volume = ui::sliderValue(r, x, 0, 100);
      snd::setVolume(volume);
    }
    else {
      speed = ui::sliderValue(r, x, 1, 10);
      input::setSpeed(speed);
    }
    invalidate(Rect(r.x - 120, r.y, r.w + 120, r.h));
  }

  void save() {
    plat::setInt("bright", bright);
    plat::setInt("volume", volume);
    plat::setInt("speed", speed);
  }

 public:
  void onOpen() override {
    bright = plat::getInt("bright", 80);
    volume = plat::getInt("volume", 60);
    speed = plat::getInt("speed", 5);
  }

  void onDraw(Canvas &c, const Rect &s) override {
    using theme::cur;
    c.fillRect(s, cur.face);
    ui::groupBox(c, themeBox(), "Theme");
    const char *names[3] = {"Retro", "Modern", "Custom"};
    for (int i = 0; i < 3; i++) ui::radio(c, radioR(i).x, radioR(i).y, names[i], theme::id() == i);
    bool custom = theme::id() == THEME_CUSTOM;
    const char *rows[2] = {"Desktop", "Windows"};
    for (int r = 0; r < 2; r++) {
      c.text(24, swatch(r, 0).y, rows[r], font_ui, custom ? cur.text : cur.textDim);
      int selIdx = plat::getInt(r ? "cTitle" : "cDesk", r ? 1 : 0);
      for (int i = 0; i < 8; i++) {
        Rect sw = swatch(r, i);
        c.fillRect(sw, custom ? hex565(SWATCH[i]) : blend565(hex565(SWATCH[i]), cur.face, 170));
        c.rect(sw, cur.flat ? cur.light : cur.dark);
        if (custom && i == selIdx) c.rect(sw.inset(-3), cur.text);
      }
    }
    ui::groupBox(c, screenBox(), "Screen and sound");
    char b[24];
    c.text(24, slider(0).y + 1, "Brightness", font_ui, cur.text);
    ui::slider(c, slider(0), bright, 5, 100);
    c.text(24, slider(1).y + 1, "Volume", font_ui, snd::available() ? cur.text : cur.textDim);
    ui::slider(c, slider(1), volume, 0, 100);
    ui::checkbox(c, soundsBox().x, soundsBox().y + 2, "Desktop sounds", snd::desktopSounds());
    if (!snd::available()) c.text(soundsBox().right() + 10, soundsBox().y + 3, "(no speaker)", font_ui, cur.textDim);
    ui::groupBox(c, mouseBox(), "Mouse");
    c.text(24, slider(2).y + 1, "Speed", font_ui, cur.text);
    ui::slider(c, slider(2), speed, 1, 10);
    input::MouseState ms = input::mouseState();
    const char *st = ms == input::MOUSE_CONNECTED ? "Connected:" : ms == input::MOUSE_CONNECTING ? "Connecting:" : "Searching for a mouse…";
    int sy = slider(2).y + 32;
    c.text(24, sy, st, font_ui, cur.textDim);
    if (ms == input::MOUSE_CONNECTED || ms == input::MOUSE_CONNECTING) c.text(24 + Canvas::textWidth(st, font_ui) + 6, sy, input::mouseName(), font_ui, cur.text);
    ui::button(c, forgetBtn(), "Forget mouse", forgetDown);
    (void)b;
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    if (e.type == EV_DOWN && e.button == BTN_LEFT) {
      for (int i = 0; i < 3; i++)
        if (radioR(i).contains(x, y)) {
          theme::apply((ThemeId)i);
          plat::setInt("theme", i);
          if (i == THEME_CUSTOM) {
            int d = plat::getInt("cDesk", 0), t = plat::getInt("cTitle", 1);
            theme::setCustom(hex565(SWATCH[d]), hex565(0xC0C0C0), hex565(SWATCH[t]), hex565(SWATCH[t]));
          }
          wm::refreshTheme();
          return;
        }
      if (theme::id() == THEME_CUSTOM)
        for (int r = 0; r < 2; r++)
          for (int i = 0; i < 8; i++)
            if (swatch(r, i).contains(x, y)) {
              plat::setInt(r ? "cTitle" : "cDesk", i);
              int d = plat::getInt("cDesk", 0), t = plat::getInt("cTitle", 1);
              theme::setCustom(hex565(SWATCH[d]), hex565(0xC0C0C0), hex565(SWATCH[t]), hex565(SWATCH[t]));
              wm::refreshTheme();
              return;
            }
      if (soundsBox().contains(x, y)) {
        snd::setDesktopSounds(!snd::desktopSounds());
        plat::setInt("sysSounds", snd::desktopSounds());
        snd::play(snd::S_NOTIFY);
        invalidate(soundsBox());
        return;
      }
      for (int i = 0; i < 3; i++)
        if (slider(i).contains(x, y)) {
          dragging = i;
          setValue(i, x);
          return;
        }
      if (forgetBtn().contains(x, y)) {
        forgetDown = true;
        invalidate(forgetBtn());
      }
    } else if (e.type == EV_MOVE && dragging >= 0) {
      setValue(dragging, x);
    } else if (e.type == EV_UP) {
      if (dragging >= 0) save();
      if (dragging == 1) snd::play(snd::S_NOTIFY);   // hear the new volume
      dragging = -1;
      if (forgetDown) {
        forgetDown = false;
        invalidate(forgetBtn());
        if (forgetBtn().contains(x, y)) {
          plat::mouseForget();
          wm::message("Mouse", "Pairing removed. Put your mouse in pairing mode – RetroDesk will connect to it.");
        }
      }
    } else if (e.type == EV_WHEEL) {
      for (int i = 0; i < 3; i++)
        if (slider(i).contains(x, y)) {
          if (i == 0) bright = bright + e.wheel * 5 < 5 ? 5 : bright + e.wheel * 5 > 100 ? 100 : bright + e.wheel * 5;
          if (i == 1) {
            volume = volume + e.wheel * 5 < 0 ? 0 : volume + e.wheel * 5 > 100 ? 100 : volume + e.wheel * 5;
            snd::setVolume(volume);
            snd::play(snd::S_CLICK);
          }
          if (i == 2) speed = speed + e.wheel < 1 ? 1 : speed + e.wheel > 10 ? 10 : speed + e.wheel;
          if (i == 0) plat::setBrightness(bright);
          if (i == 2) input::setSpeed(speed);
          save();
          invalidate();
        }
    }
  }

  uint16_t tickInterval() override { return 1000; }
  void onTick(uint32_t) override { invalidate(mouseBox()); }   // mouse status may change
};

App *create_settings() { return new SettingsApp(); }
