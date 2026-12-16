// RetroDesk – Startup: choose the apps that open automatically after start-up.
// Stored in NVS as a comma separated list of app ids ("startup").
#include "../../core/window/app.h"
#include "../../core/window/wm.h"
#include "../../core/system/platform.h"
#include <string.h>
#include <stdio.h>
#include <vector>

using theme::cur;

static bool inList(const char *list, const char *id) {
  char buf[200];
  snprintf(buf, sizeof(buf), "%s", list);
  for (char *t = strtok(buf, ","); t; t = strtok(nullptr, ","))
    if (!strcmp(t, id)) return true;
  return false;
}

// Called once after the desktop is ready
void startup_run() {
  char list[200];
  plat::getStr("startup", list, sizeof(list), "");
  char buf[200];
  snprintf(buf, sizeof(buf), "%s", list);
  for (char *t = strtok(buf, ","); t; t = strtok(nullptr, ",")) wm::openById(t);
}

class StartupApp : public App {
  std::vector<const AppInfo *> apps_;
  char list[200];
  int scroll = 0;
  static const int ROW_H = 30;
  Rect listR() const { return Rect(8, 34, clientW() - 16, clientH() - 42); }
  int visible() const { return (listR().h - 4) / ROW_H; }

 public:
  void onOpen() override {
    int n;
    const AppInfo *a = apps::list(n);
    for (int i = 0; i < n; i++)
      if (a[i].create && a[i].group != GROUP_HIDDEN && strcmp(a[i].id, "startup")) apps_.push_back(&a[i]);
    plat::getStr("startup", list, sizeof(list), "");
  }
  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, cur.face);
    c.text(10, 6, "Open after start-up:", font_ui_b, cur.text);
    Rect l = listR();
    ui::field(c, l);
    Rect old = c.clip();
    c.setClip(old.intersect(Rect(c.originX() + l.x + 2, c.originY() + l.y + 2, l.w - 4, l.h - 4)));
    for (int i = scroll; i < (int)apps_.size() && i <= scroll + visible(); i++) {
      int y = l.y + 4 + (i - scroll) * ROW_H;
      ui::checkbox(c, l.x + 10, y + 3, "", inList(list, apps_[i]->id));
      c.icon(l.x + 40, y + 3, *apps_[i]->icon, 2);
      c.text(l.x + 72, y + 3, apps_[i]->title, font_ui, cur.text);
    }
    c.setClip(old);
  }
  void onMouse(const InputEvent &e, int x, int y) override {
    if (e.type == EV_WHEEL) {
      int m = (int)apps_.size() - visible();
      scroll -= e.wheel * 2;
      if (scroll > m) scroll = m;
      if (scroll < 0) scroll = 0;
      invalidate(listR());
      return;
    }
    if (e.type != EV_DOWN || e.button != BTN_LEFT || !listR().contains(x, y)) return;
    int i = scroll + (y - listR().y - 4) / ROW_H;
    if (i < 0 || i >= (int)apps_.size()) return;
    // Toggle the app in the list
    char out[200] = "", buf[200];
    bool on = inList(list, apps_[i]->id);
    snprintf(buf, sizeof(buf), "%s", list);
    for (char *t = strtok(buf, ","); t; t = strtok(nullptr, ","))
      if (strcmp(t, apps_[i]->id)) {
        if (out[0]) strcat(out, ",");
        strcat(out, t);
      }
    if (!on) {
      if (out[0]) strcat(out, ",");
      strcat(out, apps_[i]->id);
    }
    snprintf(list, sizeof(list), "%s", out);
    plat::setStr("startup", list);
    invalidate(listR());
  }
};

App *create_startup() { return new StartupApp(); }
