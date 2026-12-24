// RetroDesk – AMOLED panel driver (RM690B0 over QSPI) built on Arduino_GFX.
// Arduino_GFX is used only to talk to the panel; all drawing is done by RetroDesk itself.
#include "../../config/board.h"
#if defined(ARDUINO) && defined(RD_PANEL_RM690B0)
#include "../../core/gfx/display.h"
#include "../power/expander.h"
#include <Arduino_GFX_Library.h>

namespace display {

static Arduino_DataBus *bus = nullptr;
static Arduino_RM690B0 *panel = nullptr;

bool begin() {
#if RD_LCD_RST_EXIO >= 0
  // V2: the panel reset line is on the IO expander
  expander::pinMode(RD_LCD_RST_EXIO, true);
  expander::write(RD_LCD_RST_EXIO, false);
  delay(20);
  expander::write(RD_LCD_RST_EXIO, true);
  delay(120);
#endif
#if RD_PWR_EN_EXIO >= 0
  expander::pinMode(RD_PWR_EN_EXIO, true);
  expander::write(RD_PWR_EN_EXIO, true);
  delay(20);
#endif
  bus = new Arduino_ESP32QSPI(RD_QSPI_CS, RD_QSPI_SCK, RD_QSPI_D0, RD_QSPI_D1, RD_QSPI_D2, RD_QSPI_D3);
  panel = new Arduino_RM690B0(bus, RD_LCD_RST, RD_ROTATION, RD_PANEL_W, RD_PANEL_H, RD_PANEL_COL_OFFSET, 0, RD_PANEL_COL_OFFSET, 0);
  if (!panel->begin(80000000)) return false;
  panel->fillScreen(0x0000);
  panel->setBrightness(200);
  return true;
}

int width() { return RD_SCREEN_W; }
int height() { return RD_SCREEN_H; }
const char *name() { return "RM690B0 AMOLED (QSPI)"; }

void push(int x, int y, int w, int h, uint16_t *px) { panel->draw16bitRGBBitmap(x, y, px, w, h); }
void sync() {}
void lockBus() {}   // the S3 board has the SD card on its own bus
void unlockBus() {}

void setBrightness(uint8_t pct) {
  if (pct > 100) pct = 100;
  panel->setBrightness(10 + pct * 245 / 100);
}

}  // namespace display
#endif
