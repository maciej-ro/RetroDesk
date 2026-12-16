// RetroDesk – System information (CPU, memory, temperature, battery, storage, mouse)
#include "../../core/window/app.h"
#include "../../core/system/platform.h"
#include "../../config/version.h"
#include <stdio.h>
#include <math.h>

class SysInfoApp : public App {
  plat::SysInfo si;

  static void kb(char *b, size_t n, uint64_t bytes) {
    if (bytes >= 1024ull * 1024 * 1024) snprintf(b, n, "%.1f GB", bytes / 1073741824.0);
    else if (bytes >= 1024 * 1024) snprintf(b, n, "%.1f MB", bytes / 1048576.0);
    else snprintf(b, n, "%u KB", (unsigned)(bytes / 1024));
  }

  void row(Canvas &c, int &y, const char *k, const char *v) {
    c.text(16, y, k, font_ui, theme::cur.textDim);
    c.text(140, y, v, font_ui, theme::cur.text);
    y += 24;
  }

  void bar(Canvas &c, int &y, const char *k, uint64_t used, uint64_t total) {
    char a[16], b[16], t[48];
    kb(a, sizeof(a), used);
    kb(b, sizeof(b), total);
    snprintf(t, sizeof(t), "%s / %s", a, b);
    c.text(16, y, k, font_ui, theme::cur.textDim);
    c.text(140, y, t, font_ui, theme::cur.text);
    int pct = total ? (int)(used * 100 / total) : 0;
    ui::progress(c, Rect(16, y + 24, clientW() - 32, 16), pct, theme::cur.accent);
    y += 48;
  }

 public:
  void onOpen() override { plat::sysInfo(si); }
  uint16_t tickInterval() override { return 1000; }
  void onTick(uint32_t) override {
    plat::sysInfo(si);
    invalidate();
  }

  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, theme::cur.face);
    char b[64];
    int y = 10;
    snprintf(b, sizeof(b), "%s, %d cores @ %d MHz", si.chip, si.cores, si.cpuMHz);
    row(c, y, "CPU", b);
    if (si.cpuLoad[1] >= 0) {
      snprintf(b, sizeof(b), "desktop core: %d%% busy", si.cpuLoad[1]);
      row(c, y, "Load", b);
    }
    if (!isnan(si.tempC)) {
      snprintf(b, sizeof(b), "%.1f °C", si.tempC);
      row(c, y, "Temperature", b);
    }
    uint32_t up = si.uptimeS;
    snprintf(b, sizeof(b), "%luh %02lum %02lus", (unsigned long)(up / 3600), (unsigned long)(up / 60 % 60), (unsigned long)(up % 60));
    row(c, y, "Uptime", b);
    if (si.batteryPct >= 0) {
      snprintf(b, sizeof(b), "%d%%  (%.2f V)%s", si.batteryPct, si.batteryV, si.charging ? "  charging" : "");
      row(c, y, "Battery", b);
    } else
      row(c, y, "Battery", "not connected");
    const char *ms = input::mouseState() == input::MOUSE_CONNECTED ? input::mouseName()
                     : input::mouseState() == input::MOUSE_CONNECTING ? "connecting…"
                     : input::mouseState() == input::MOUSE_SEARCHING ? "searching…" : "off";
    row(c, y, "Mouse", ms);
    y += 4;
    bar(c, y, "RAM", si.heapTotal - si.heapFree, si.heapTotal);
    if (si.psramTotal) bar(c, y, "PSRAM", si.psramTotal - si.psramFree, si.psramTotal);
    if (si.sdMounted) bar(c, y, "SD card", si.sdUsed, si.sdTotal);
    else row(c, y, "SD card", "no card");
  }
};

App *create_sysinfo() { return new SysInfoApp(); }
