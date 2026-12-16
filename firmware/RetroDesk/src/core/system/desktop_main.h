// RetroDesk – start-up sequence and main loop shared by the firmware and the simulator
#pragma once
namespace desktop {
void applySavedSettings();   // theme, cursor speed, brightness
void loopOnce();             // process input, ticks, rendering (one frame)
}
