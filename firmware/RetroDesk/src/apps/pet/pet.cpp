// RetroDesk – Pixel, a virtual pet. It hatches from an egg, gets hungry, bored, tired and messy
// over time (also while the board is off: the clock catches up), and grows up over a few days.
// Feed it, play with it, clean up, switch the light off for the night, pet it by clicking it.
// Shaking the board (motion sensor) makes it dizzy. It never dies: neglected, it gets sick and
// needs medicine.
#include "../../core/window/app.h"
#include "../../core/window/dialogs.h"
#include "../../core/window/wm.h"
#include "../../core/audio/sound.h"
#include "../../core/system/motion.h"
#include "../../core/system/platform.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

using theme::cur;

class PetApp : public App {
  // ---- state (saved) ----
  float food = 80, fun = 80, energy = 80, clean = 90, health = 100;
  int poops = 0;
  bool asleep = false;
  int64_t born = 0, last = 0;   // epoch seconds (or uptime seconds if the clock is not set)
  float poopTimer = 0;
  char name[16] = "Pixel";
  // ---- animation ----
  uint32_t animT = 0, eatUntil = 0, playUntil = 0, dizzyUntil = 0, heartsUntil = 0, lastPet = 0;
  uint32_t lastSim = 0, lastSave = 0;
  float prevMag = -1;   // -1: no reading yet
  int down = -1;
  enum { B_FEED, B_PLAY, B_CLEAN, B_LIGHT, B_MED, B_COUNT };

  static int64_t nowS() {
    struct tm t;
    if (plat::localTime(&t)) return (int64_t)time(nullptr);
    return plat::millis() / 1000;
  }
  float ageDays() const { return (nowS() - born) / 86400.0f; }
  int stage() const {   // 0 egg, 1 baby, 2 child, 3 adult
    float d = ageDays();
    return nowS() - born < 60 ? 0 : d < 1 ? 1 : d < 4 ? 2 : 3;
  }
  bool sick() const { return health < 40; }

  static float clamp(float v) { return v < 0 ? 0 : v > 100 ? 100 : v; }
  void advance(float h) {   // h hours pass
    while (h > 0) {
      float s = h > 0.1f ? 0.1f : h;
      h -= s;
      if (asleep) {
        food -= 3 * s, fun -= 1 * s, energy += 20 * s, clean -= 1 * s;
        if (energy >= 100) asleep = false;   // wakes up rested
      } else {
        food -= 10 * s, fun -= 8 * s, energy -= 5 * s, clean -= 3 * s;
        poopTimer += s;
        if (poopTimer > 2.5f) poopTimer = 0, poops = poops < 4 ? poops + 1 : 4;
      }
      bool bad = food < 15 || clean < 15 || poops >= 3 || energy < 5;
      health += (bad ? -10 : 5) * s;
      food = clamp(food), fun = clamp(fun), energy = clamp(energy), clean = clamp(clean), health = clamp(health);
    }
  }
  void load() {
    born = (int64_t)plat::getInt("petBornH", 0) << 20 | (uint32_t)plat::getInt("petBornL", 0);
    if (born == 0) {   // a new egg
      born = nowS();
      last = born;
      save();
      return;
    }
    last = (int64_t)plat::getInt("petLastH", 0) << 20 | (uint32_t)plat::getInt("petLastL", 0);
    food = plat::getInt("petFood", 80), fun = plat::getInt("petFun", 80), energy = plat::getInt("petEn", 80);
    clean = plat::getInt("petCln", 90), health = plat::getInt("petHp", 100), poops = plat::getInt("petPoop", 0);
    asleep = plat::getInt("petSleep", 0);
    plat::getStr("petName", name, sizeof(name), "Pixel");
    int64_t gone = nowS() - last;
    if (gone > 0 && gone < 7 * 86400) advance(gone / 3600.0f);   // catch up (max. a week)
    last = nowS();
  }
  void save() {
    plat::setInt("petBornH", (int32_t)(born >> 20)), plat::setInt("petBornL", (int32_t)(born & 0xFFFFF));
    plat::setInt("petLastH", (int32_t)(last >> 20)), plat::setInt("petLastL", (int32_t)(last & 0xFFFFF));
    plat::setInt("petFood", (int)food), plat::setInt("petFun", (int)fun), plat::setInt("petEn", (int)energy);
    plat::setInt("petCln", (int)clean), plat::setInt("petHp", (int)health), plat::setInt("petPoop", poops);
    plat::setInt("petSleep", asleep);
  }

  Rect room() const { return Rect(4, 4, clientW() - 8, clientH() - 160); }
  Rect btn(int i) const {
    int w = (clientW() - 8 - 4 * 6) / 5;
    return Rect(4 + i * (w + 6), clientH() - 42, w, 36);
  }
  Rect petRect() const {
    Rect r = room();
    int sz = 70 + stage() * 22;
    return Rect(r.x + r.w / 2 - sz / 2, r.bottom() - 40 - sz, sz, sz);
  }

  void drawPet(Canvas &c, uint32_t t) {
    Rect r = room();
    int st = stage();
    Rect p = petRect();
    int cx = p.x + p.w / 2, base = p.bottom();
    float ph = t / 1000.0f;
    bool dizzy = t < dizzyUntil, playing = t < playUntil, eating = t < eatUntil;
    int bob = asleep ? (int)(sinf(ph * 1.5f) * 2) : playing ? -(int)(fabsf(sinf(ph * 8)) * 26) : (int)(sinf(ph * 3) * 4);
    if (st == 0) {   // egg that wobbles more and more
      float wob = sinf(ph * 6) * (3 + (nowS() - born) / 10.0f);
      int ex = cx + (int)wob;
      c.fillCircle(ex, base - 36, 30, hex565(0xF4EBD6));
      c.fillCircle(ex, base - 58, 22, hex565(0xF4EBD6));
      c.fillCircle(ex - 10, base - 44, 5, hex565(0x7EC8E3));
      c.fillCircle(ex + 12, base - 30, 6, hex565(0x7EC8E3));
      c.fillCircle(ex + 4, base - 62, 4, hex565(0x7EC8E3));
      return;
    }
    static const uint32_t BODY[4] = {0, 0xE868B8, 0xF08A24, 0x2BB3A8};
    uint16_t body = hex565(BODY[st]);
    if (sick()) body = blend565(body, hex565(0x80C040), 110);
    int w = p.w, h = p.h * 85 / 100, top = base - h + bob;
    // shadow, body, feet
    c.fillRoundRect(cx - w / 2 + 6, base - 6, w - 12, 8, 4, blend565(hex565(0x000000), cur.face, 160));
    c.fillRoundRect(cx - w / 2, top, w, h - 6, w / 3, body);
    c.fillRoundRect(cx - w / 3, base - 12 + bob / 3, w / 4, 12, 5, blend565(body, 0, 60));
    c.fillRoundRect(cx + w / 12, base - 12 + bob / 3, w / 4, 12, 5, blend565(body, 0, 60));
    if (st >= 2) {   // ears
      c.fillCircle(cx - w / 3, top + 4, w / 9, body);
      c.fillCircle(cx + w / 3, top + 4, w / 9, body);
    }
    // face
    int ey = top + h / 3, ex = w / 5, er = w / 14 + 2;
    bool blink = (t / 100) % 37 == 0;
    float mood = (food + fun + clean + energy) / 4;
    if (asleep || blink) {
      c.fillRect(cx - ex - er, ey, er * 2, 3, 0x0000);
      c.fillRect(cx + ex - er, ey, er * 2, 3, 0x0000);
    } else if (dizzy || sick()) {
      for (int s = -1; s <= 1; s += 2) {   // swirly eyes
        c.circle(cx + s * ex, ey, er, 0x0000);
        c.circle(cx + s * ex, ey, er / 2, 0x0000);
      }
    } else {
      int look = playing ? (int)(sinf(ph * 8) * 3) : 0;
      for (int s = -1; s <= 1; s += 2) {
        c.fillCircle(cx + s * ex, ey, er, 0xFFFF);
        c.fillCircle(cx + s * ex + look, ey + 1, er * 2 / 3, 0x0000);
        c.fillCircle(cx + s * ex + look - 1, ey - 2, 2, 0xFFFF);
      }
    }
    // cheeks
    c.fillCircle(cx - ex - er - 4, ey + er + 6, er / 2 + 1, blend565(body, hex565(0xFF4080), 120));
    c.fillCircle(cx + ex + er + 4, ey + er + 6, er / 2 + 1, blend565(body, hex565(0xFF4080), 120));
    // mouth
    int my = ey + er + 12;
    if (eating) {
      int o = (t / 120) % 2 ? 7 : 3;
      c.fillCircle(cx, my + 2, o, hex565(0x601020));
    } else if (asleep) {
      c.fillRect(cx - 4, my, 8, 2, 0x0000);
    } else {
      int curve = mood > 60 && !sick() ? 1 : mood < 35 || sick() ? -1 : 0;
      for (int k = -8; k <= 8; k++) {
        int dy = curve * (64 - k * k) / 16;
        c.fillRect(cx + k, my + dy, 2, 2, 0x0000);
      }
    }
    // extras
    if (asleep) {
      int zx = cx + w / 2, zy = top - 10 - (int)(fmodf(ph * 10, 30));
      c.text(zx, zy, "z", font_ui_b, 0xFFFF);
      c.text(zx + 12, zy - 16, "Z", font_ui_b, 0xFFFF);
    }
    if (t < heartsUntil)
      for (int k = 0; k < 3; k++) {
        int hx = cx - 30 + k * 30, hy = top - 16 - (int)((heartsUntil - t) % 900 / 30) + k * 6;
        c.fillCircle(hx - 4, hy, 5, hex565(0xE0383C));
        c.fillCircle(hx + 4, hy, 5, hex565(0xE0383C));
        for (int j = 0; j < 7; j++) c.fillRect(hx - 8 + j, hy + 2 + j, 17 - 2 * j, 1, hex565(0xE0383C));
      }
    if (playing) {   // the ball
      int bx = cx + w / 2 + 30, by = base - 20 - (int)(fabsf(sinf(ph * 8 + 1.5f)) * 60);
      c.fillCircle(bx, by, 12, hex565(0xF5D33B));
      c.fillRect(bx - 12, by - 2, 24, 4, hex565(0xE0383C));
    }
    if (dizzy) c.text(cx - 6, top - 30, "?", font_big, 0xFFFF);
    (void)r;
  }

  void bar(Canvas &c, int x, int y, int w, const char *label, float v) {
    c.text(x, y, label, font_ui, cur.text);
    Rect b(x + 80, y + 4, w - 80, 14);
    c.fillRect(b, cur.field);
    ui::bevel(c, b, false);
    uint16_t col = v > 50 ? hex565(0x3CB043) : v > 25 ? hex565(0xF5D33B) : hex565(0xE0383C);
    c.fillRect(b.x + 2, b.y + 2, (b.w - 4) * (int)v / 100, b.h - 4, col);
  }

  void act(int a) {
    uint32_t t = plat::millis();
    if (stage() == 0) return;
    switch (a) {
      case B_FEED:
        if (asleep) return;
        if (food > 95) {
          snd::play(snd::S_SAD);   // full, refuses
          return;
        }
        food = clamp(food + 30), clean = clamp(clean - 4);
        eatUntil = t + 1500;
        snd::play(snd::S_EAT);
        break;
      case B_PLAY:
        if (asleep) return;
        if (energy < 10) {
          snd::play(snd::S_SAD);
          return;
        }
        fun = clamp(fun + 25), energy = clamp(energy - 10), food = clamp(food - 5);
        playUntil = t + 2500;
        snd::play(snd::S_HAPPY);
        break;
      case B_CLEAN:
        if (poops == 0 && clean > 90) return;
        poops = 0, clean = 100;
        heartsUntil = t + 1200;
        snd::play(snd::S_TRASH);
        break;
      case B_LIGHT:
        asleep = !asleep;
        snd::play(snd::S_CLICK);
        break;
      case B_MED:
        if (!sick()) return;
        health = clamp(health + 45);
        snd::play(snd::S_NOTIFY);
        break;
    }
    save();
    invalidate();
  }

 public:
  void onOpen() override {
    load();
    lastSim = plat::millis();
  }
  bool onClose() override {
    last = nowS();
    save();
    return true;
  }
  uint16_t tickInterval() override { return 100; }
  void onTick(uint32_t now) override {
    animT = now;
    int stBefore = stage();
    if (now - lastSim >= 10000) {   // stats move every 10 s
      advance((now - lastSim) / 3600000.0f);
      lastSim = now;
      last = nowS();
    }
    if (now - lastSave >= 300000) lastSave = now, save();
    // shaking: a sudden change of the acceleration
    float x, y, z;
    if (motion::read(x, y, z)) {
      float m = sqrtf(x * x + y * y + z * z);
      if (prevMag >= 0 && fabsf(m - prevMag) > 0.8f && now > dizzyUntil && stage() > 0) {
        dizzyUntil = now + 2500;
        if (asleep) asleep = false, fun = clamp(fun - 5), snd::play(snd::S_SAD);
        else fun = clamp(fun + 3), snd::play(snd::S_BOUNCE);
      }
      prevMag = m;
    }
    if (stBefore == 0 && stage() == 1) {   // it hatched!
      snd::play(snd::S_HAPPY);
      int wid = win->id;
      dialogs::prompt("It hatched!", "Give your pet a name:", name, [wid](const char *t) {
        if (Window *w = wm::findWindow(wid)) {
          PetApp *p = (PetApp *)w->app;
          if (t && *t) snprintf(p->name, sizeof(p->name), "%s", t), plat::setStr("petName", p->name);
          p->invalidate();
        }
      });
    }
    invalidate(room());
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    Rect r = room();
    uint16_t wall = asleep ? hex565(0x1A2240) : hex565(0xBFE3F2), floorC = asleep ? hex565(0x2A2A44) : hex565(0xE8D2A8);
    c.fillRect(r.x, r.y, r.w, r.h - 40, wall);
    c.fillRect(r.x, r.bottom() - 40, r.w, 40, floorC);
    if (!asleep) c.fillCircle(r.right() - 40, r.y + 36, 18, hex565(0xF5D33B));   // sun in the window
    else c.fillCircle(r.right() - 40, r.y + 36, 14, hex565(0xE8E8F0));
    for (int i = 0; i < poops; i++) {
      int px = r.x + 30 + i * 34, py = r.bottom() - 16;
      c.fillCircle(px, py, 10, hex565(0x8A5A2B));
      c.fillCircle(px, py - 9, 7, hex565(0x8A5A2B));
      c.fillCircle(px, py - 16, 4, hex565(0x8A5A2B));
    }
    drawPet(c, animT ? animT : plat::millis());
    char t[48];
    int st = stage();
    static const char *STAGE[4] = {"an egg", "a baby", "a child", "grown up"};
    if (st == 0) snprintf(t, sizeof(t), "An egg… something is moving");
    else snprintf(t, sizeof(t), "%s, %s%s", name, STAGE[st], sick() ? " – sick!" : asleep ? " – sleeping" : "");
    c.textAligned(Rect(r.x + 8, r.y + 4, r.w - 80, 24), t, font_ui_b, asleep ? 0xFFFF : 0x0000, ALIGN_LEFT);
    int by = r.bottom() + 8, bw = clientW() / 2 - 12;
    bar(c, 8, by, bw, "Food", food);
    bar(c, clientW() / 2 + 4, by, bw, "Fun", fun);
    bar(c, 8, by + 26, bw, "Energy", energy);
    bar(c, clientW() / 2 + 4, by + 26, bw, "Clean", clean);
    bar(c, 8, by + 52, bw, "Health", health);
    static const char *L[B_COUNT] = {"Feed", "Play", "Clean", "Light", "Medicine"};
    for (int i = 0; i < B_COUNT; i++) {
      bool en = st > 0 && (i == B_LIGHT || i == B_CLEAN || (i == B_MED ? sick() : !asleep));
      ui::button(c, btn(i), i == B_LIGHT ? (asleep ? "Wake" : "Light") : L[i], down == i, en);
    }
  }

  void onMouse(const InputEvent &e, int x, int y) override {
    int hit = -1;
    for (int i = 0; i < B_COUNT; i++)
      if (btn(i).contains(x, y)) hit = i;
    uint32_t t = plat::millis();
    if (e.type == EV_DOWN && e.button == BTN_LEFT && hit < 0 && petRect().contains(x, y) && stage() > 0 && !asleep && t - lastPet > 1500) {
      lastPet = t;   // petting
      fun = clamp(fun + 5);
      heartsUntil = t + 1200;
      snd::play(snd::S_HAPPY);
      return;
    }
    if (e.type == EV_DOWN && e.button == BTN_LEFT && hit >= 0) {
      down = hit;
      invalidate();
    } else if (e.type == EV_UP && down >= 0) {
      int d = down;
      down = -1;
      invalidate();
      if (d == hit) act(d);
    }
  }
};

App *create_pet() { return new PetApp(); }
