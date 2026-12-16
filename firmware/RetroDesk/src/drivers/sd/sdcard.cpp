// RetroDesk – SD card in SPI mode on its own SPI bus
#include "../../config/board.h"
#if defined(ARDUINO) && !defined(RD_SD_SHARED_BUS)
#include "sdcard.h"
#include "../../config/board.h"
#include <SD.h>
#include <SPI.h>

namespace sdcard {
static bool ok = false;
static SPIClass sdSpi(HSPI);   // FSPI is used by the QSPI display

bool begin() {
  sdSpi.begin(RD_SD_SCK, RD_SD_MISO, RD_SD_MOSI, RD_SD_CS);
  ok = SD.begin(RD_SD_CS, sdSpi, 20000000, "/sd");
  return ok;
}
bool mounted() { return ok; }
uint64_t totalBytes() { return ok ? SD.totalBytes() : 0; }
uint64_t usedBytes() { return ok ? SD.usedBytes() : 0; }
const char *typeName() {
  if (!ok) return "none";
  switch (SD.cardType()) {
    case CARD_MMC: return "MMC";
    case CARD_SD: return "SD";
    case CARD_SDHC: return "SDHC";
    default: return "unknown";
  }
}
}  // namespace sdcard
#endif
