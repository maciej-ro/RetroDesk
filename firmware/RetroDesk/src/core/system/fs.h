// RetroDesk – file system helpers on top of POSIX calls (the SD card is mounted in the VFS,
// so the same code works on the ESP32 and in the simulator). Paths are absolute, e.g. "/sd/music".
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <vector>

namespace fsx {
struct Entry {
  char name[64];
  bool dir;
  uint32_t size;
};
const char *root();                                   // "/sd"
bool list(const char *path, std::vector<Entry> &out); // folders first, then files, sorted by name
bool isDir(const char *path);
bool exists(const char *path);
bool makeDir(const char *path);
bool removeAll(const char *path);                     // file or folder with everything inside
bool renameTo(const char *from, const char *to);
void join(char *out, size_t n, const char *dir, const char *name);
const char *baseName(const char *path);
void parent(char *path);                              // cut the last component (not above root)
const char *ext(const char *name);                    // lower-case extension without the dot, "" if none
void sizeText(uint64_t bytes, char *out, size_t n);   // "1.2 MB"
bool space(uint64_t &total, uint64_t &freeBytes);     // of the card

// Copying runs in small steps so the desktop stays responsive (call step() from a tick)
class CopyJob {
 public:
  bool start(const char *src, const char *dstDir, bool move);
  bool step(uint32_t budgetBytes = 16384);   // returns false when finished
  bool active() const { return running; }
  bool failed() const { return error; }
  uint32_t doneBytes() const { return done; }
  uint32_t totalBytes() const { return total; }
  const char *current() const { return curName; }
  ~CopyJob();

 private:
  struct Item {
    char src[160], dst[160];
    bool dir;
    uint32_t size;
  };
  void plan(const char *src, const char *dst);
  std::vector<Item> items;
  size_t idx = 0;
  void *in = nullptr, *out = nullptr;
  bool running = false, error = false, moveAfter = false;
  char moveSrc[160] = "";
  uint32_t done = 0, total = 0;
  char curName[64] = "";
  uint8_t *buf = nullptr;
};
}  // namespace fsx
