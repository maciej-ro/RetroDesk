// RetroDesk – motion sensor (accelerometer) in screen coordinates.
// x points right, y points down, z points out of the screen towards you; values in g.
// Lying flat with the screen up reads (0, 0, +1); standing on its bottom edge reads (0, -1, 0).
// How the chip is mounted differs between boards, so the axes are found with a two-step
// calibration (Level app) and saved.
#pragma once

namespace motion {
bool begin();
bool available();
bool read(float &x, float &y, float &z);   // false when there is no sensor
bool calibrated();
// Calibration: call calibrateFlat() with the board lying flat (screen up), then
// calibrateUpright() with the board standing on its bottom edge. Returns false if the
// readings make no sense (moved too much, same position twice).
bool calibrateFlat();
bool calibrateUpright();
void resetCalibration();

// Implemented by the board driver (drivers/motion) or the simulator: raw chip axes in g.
bool hwBegin();
bool hwRead(float raw[3]);
}  // namespace motion
