// RetroDesk – motion sensor axis mapping and calibration (board independent).
#include "motion.h"
#include "platform.h"
#include <math.h>

namespace motion {

static bool ok = false;
// For each screen axis (x, y, z): which chip axis (0..2) and its sign.
static int axisOf[3] = {0, 1, 2}, signOf[3] = {1, 1, 1};
static bool haveCal = false;
static float flatRaw[3];
static bool flatDone = false;

static void load() {
  int v = plat::getInt("imuMap", -1);   // packed: 3 bits per axis (index + sign)
  if (v < 0) return;
  for (int i = 0; i < 3; i++) {
    int a = (v >> (i * 3)) & 7;
    axisOf[i] = a & 3;
    signOf[i] = (a & 4) ? -1 : 1;
  }
  haveCal = true;
}
static void save() {
  int v = 0;
  for (int i = 0; i < 3; i++) v |= (axisOf[i] | (signOf[i] < 0 ? 4 : 0)) << (i * 3);
  plat::setInt("imuMap", v);
  haveCal = true;
}

bool begin() {
  ok = hwBegin();
  load();
  return ok;
}
bool available() { return ok; }
bool calibrated() { return haveCal; }

bool read(float &x, float &y, float &z) {
  float r[3];
  if (!ok || !hwRead(r)) return false;
  x = signOf[0] * r[axisOf[0]];
  y = signOf[1] * r[axisOf[1]];
  z = signOf[2] * r[axisOf[2]];
  return true;
}

static int dominant(const float r[3], int skip) {
  int best = -1;
  for (int i = 0; i < 3; i++)
    if (i != skip && (best < 0 || fabsf(r[i]) > fabsf(r[best]))) best = i;
  return best;
}

bool calibrateFlat() {
  if (!ok || !hwRead(flatRaw)) return false;
  int k = dominant(flatRaw, -1);
  if (fabsf(flatRaw[k]) < 0.75f) return false;   // not lying still and flat
  flatDone = true;
  return true;
}

bool calibrateUpright() {
  float r[3];
  if (!ok || !flatDone || !hwRead(r)) return false;
  int zk = dominant(flatRaw, -1);
  int yk = dominant(r, zk);
  if (fabsf(r[yk]) < 0.6f) return false;   // not standing up
  int zs = flatRaw[zk] > 0 ? 1 : -1;       // face up: z reads +1
  int ys = r[yk] > 0 ? -1 : 1;             // upright: y (down) reads -1
  // x completes the frame: x = z × y in chip space (screen x right, y down, z out of the screen)
  float zv[3] = {0, 0, 0}, yv[3] = {0, 0, 0};
  zv[zk] = zs;
  yv[yk] = ys;
  float xv[3] = {zv[1] * yv[2] - zv[2] * yv[1], zv[2] * yv[0] - zv[0] * yv[2], zv[0] * yv[1] - zv[1] * yv[0]};
  int xk = dominant(xv, -1);
  axisOf[0] = xk;
  signOf[0] = xv[xk] > 0 ? 1 : -1;
  axisOf[1] = yk;
  signOf[1] = ys;
  axisOf[2] = zk;
  signOf[2] = zs;
  flatDone = false;
  save();
  return true;
}

void resetCalibration() {
  for (int i = 0; i < 3; i++) axisOf[i] = i, signOf[i] = 1;
  haveCal = false;
  plat::setInt("imuMap", -1);
}

}  // namespace motion
