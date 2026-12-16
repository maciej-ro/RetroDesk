// RetroDesk – picture files: JPEG, PNG and BMP from the SD card.
// Pictures are decoded in horizontal bands and scaled on the fly, so even a big photo can be shown
// on a board without PSRAM: only a few rows are in memory at any time.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <functional>

namespace img {

struct Result {
  int srcW = 0, srcH = 0;   // size of the picture in the file
  int w = 0, h = 0;         // size after scaling
  const char *type = "";    // "JPEG", "PNG", "BMP"
  char err[64] = "";        // set when decode() returns false
};

// Receives rows y .. y+h-1 of the scaled picture, top to bottom. px holds h rows of w pixels
// (native RGB565; w is the scaled width). The buffer is reused after the call returns.
typedef std::function<void(int y, int h, int w, const uint16_t *px)> BandSink;

bool isPicture(const char *name);   // by extension
// The size decode() will produce for a picture of srcW x srcH.
void fitSize(int srcW, int srcH, int maxW, int maxH, int maxUp, int &w, int &h);
// Read only the size and type.
bool probe(const char *path, Result &r);
// Decode the picture so it fits into maxW x maxH, keeping its proportions. Small pictures are
// enlarged at most maxUp times (1 = never enlarge). `background` (0xRRGGBB) shows through
// transparent PNG pixels.
bool decode(const char *path, int maxW, int maxH, int maxUp, uint32_t background, const BandSink &sink, Result &r);

}  // namespace img
