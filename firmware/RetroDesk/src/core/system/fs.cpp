// RetroDesk – file system helpers
#include "fs.h"
#include "platform.h"
#include "../gfx/display.h"
#include <dirent.h>
#include <sys/stat.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <unistd.h>
#include <algorithm>
#ifdef ARDUINO
#include <esp_vfs_fat.h>
#else
#include <sys/statvfs.h>
#endif
#include <string>

namespace fsx {

const char *root() { return plat::fsRoot(); }

bool list(const char *path, std::vector<Entry> &out) {
  display::BusGuard bus;
  out.clear();
  DIR *d = opendir(path);
  if (!d) return false;
  struct dirent *e;
  while ((e = readdir(d))) {
    if (e->d_name[0] == '.') continue;   // ".", ".." and hidden files
    Entry en;
    snprintf(en.name, sizeof(en.name), "%.63s", e->d_name);
    char full[256];
    join(full, sizeof(full), path, e->d_name);
    struct stat st;
    if (stat(full, &st) == 0) {
      en.dir = S_ISDIR(st.st_mode);
      en.size = en.dir ? 0 : (uint32_t)st.st_size;
    } else {
      en.dir = e->d_type == DT_DIR;
      en.size = 0;
    }
    out.push_back(en);
  }
  closedir(d);
  std::sort(out.begin(), out.end(), [](const Entry &a, const Entry &b) {
    if (a.dir != b.dir) return a.dir;
    return strcasecmp(a.name, b.name) < 0;
  });
  return true;
}

bool isDir(const char *p) {
  display::BusGuard bus;
  struct stat st;
  return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}
bool exists(const char *p) {
  display::BusGuard bus;
  struct stat st;
  return stat(p, &st) == 0;
}
bool makeDir(const char *p) {
  display::BusGuard bus;
  return mkdir(p, 0777) == 0;
}
bool renameTo(const char *a, const char *b) {
  display::BusGuard bus;
  return !exists(b) && rename(a, b) == 0;
}

bool removeAll(const char *p) {
  display::BusGuard bus;
  if (!isDir(p)) return unlink(p) == 0;
  std::vector<Entry> list_;
  DIR *d = opendir(p);
  if (d) {   // include hidden files too
    struct dirent *e;
    std::vector<std::string> names;
    while ((e = readdir(d)))
      if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) names.push_back(e->d_name);
    closedir(d);
    for (auto &n : names) {
      char full[256];
      join(full, sizeof(full), p, n.c_str());
      if (!removeAll(full)) return false;
    }
  }
  return rmdir(p) == 0;
}

void join(char *out, size_t n, const char *dir, const char *name) {
  size_t l = strlen(dir);
  snprintf(out, n, "%s%s%s", dir, (l && dir[l - 1] == '/') ? "" : "/", name);
}

const char *baseName(const char *p) {
  const char *s = strrchr(p, '/');
  return s ? s + 1 : p;
}

void parent(char *p) {
  if (!strcmp(p, root())) return;
  char *s = strrchr(p, '/');
  if (s && s != p) *s = 0;
  if (strlen(p) < strlen(root())) strcpy(p, root());
}

const char *ext(const char *name) {
  static char e[8];
  const char *d = strrchr(name, '.');
  if (!d || d == name) return "";
  int i = 0;
  for (d++; *d && i < 7; d++) e[i++] = tolower((unsigned char)*d);
  e[i] = 0;
  return e;
}

void sizeText(uint64_t b, char *out, size_t n) {
  if (b >= 1024ull * 1024 * 1024) snprintf(out, n, "%.1f GB", b / 1073741824.0);
  else if (b >= 1024 * 1024) snprintf(out, n, "%.1f MB", b / 1048576.0);
  else if (b >= 1024) snprintf(out, n, "%.0f KB", b / 1024.0);
  else snprintf(out, n, "%u B", (unsigned)b);
}

// ---- copy job -------------------------------------------------------------------------------
void CopyJob::plan(const char *src, const char *dst) {
  Item it;
  snprintf(it.src, sizeof(it.src), "%s", src);
  snprintf(it.dst, sizeof(it.dst), "%s", dst);
  it.dir = isDir(src);
  it.size = 0;
  if (!it.dir) {
    struct stat st;
    if (stat(src, &st) == 0) it.size = st.st_size;
    total += it.size;
  }
  items.push_back(it);
  if (it.dir) {
    std::vector<Entry> sub;
    list(src, sub);
    for (auto &e : sub) {
      char s2[160], d2[160];
      join(s2, sizeof(s2), src, e.name);
      join(d2, sizeof(d2), dst, e.name);
      plan(s2, d2);
    }
  }
}

bool CopyJob::start(const char *src, const char *dstDir, bool move) {
  items.clear();
  idx = 0;
  done = total = 0;
  error = false;
  char dst[160];
  join(dst, sizeof(dst), dstDir, baseName(src));
  size_t ls = strlen(src);
  if (!strncmp(dst, src, ls) && dst[ls] == '/') {   // a folder cannot go into itself
    error = true;
    return false;
  }
  if (exists(dst)) {
    if (move) {   // moving onto an existing name (or onto itself): nothing to do
      error = strcmp(dst, src) != 0;
      return false;
    }
    // Copy next to an existing file: "name (2).txt", "name (3).txt", ...
    const char *b = baseName(src);
    const char *dot = strrchr(b, '.');
    int stem = (dot && dot != b && !isDir(src)) ? (int)(dot - b) : (int)strlen(b);
    for (int k = 2; k < 100 && exists(dst); k++) {
      char nm[96];
      snprintf(nm, sizeof(nm), "%.*s (%d)%s", stem, b, k, b + stem);
      join(dst, sizeof(dst), dstDir, nm);
    }
  }
  if (move && renameTo(src, dst)) {   // same card: moving is just a rename
    running = false;
    return true;
  }
  plan(src, dst);
  moveAfter = move;
  snprintf(moveSrc, sizeof(moveSrc), "%s", src);
  if (!buf) buf = (uint8_t *)malloc(4096);
  running = buf != nullptr;
  error = !running;
  return running;
}

bool CopyJob::step(uint32_t budget) {
  if (!running) return false;
  while (budget > 0 && idx < items.size()) {
    Item &it = items[idx];
    snprintf(curName, sizeof(curName), "%s", baseName(it.src));
    if (it.dir) {
      if (!isDir(it.dst) && !makeDir(it.dst)) { error = true; break; }
      idx++;
      continue;
    }
    if (!in) {
      in = fopen(it.src, "rb");
      out = fopen(it.dst, "wb");
      if (!in || !out) { error = true; break; }
    }
    size_t n = fread(buf, 1, 4096, (FILE *)in);
    if (n > 0 && fwrite(buf, 1, n, (FILE *)out) != n) { error = true; break; }
    done += n;
    budget = budget > n ? budget - n : 0;
    if (n < 4096) {   // end of this file
      fclose((FILE *)in);
      fclose((FILE *)out);
      in = out = nullptr;
      idx++;
    }
    if (n == 0) budget = 0;
  }
  if (error || idx >= items.size()) {
    if (in) fclose((FILE *)in);
    if (out) fclose((FILE *)out);
    in = out = nullptr;
    if (!error && moveAfter) removeAll(moveSrc);
    running = false;
  }
  return running;
}

CopyJob::~CopyJob() {
  if (in) fclose((FILE *)in);
  if (out) fclose((FILE *)out);
  free(buf);
}

bool space(uint64_t &total, uint64_t &freeBytes) {
  display::BusGuard bus;
#ifdef ARDUINO
  return esp_vfs_fat_info(root(), &total, &freeBytes) == ESP_OK;
#else
  struct statvfs v;
  if (statvfs(root(), &v)) return false;
  total = (uint64_t)v.f_blocks * v.f_frsize;
  freeBytes = (uint64_t)v.f_bavail * v.f_frsize;
  return true;
#endif
}

}  // namespace fsx
