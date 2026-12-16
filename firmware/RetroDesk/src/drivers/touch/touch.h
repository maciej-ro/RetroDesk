// RetroDesk – capacitive touch (FT6336). Taps act as a left mouse button.
#pragma once
namespace touch {
bool begin();
void poll();      // call from the UI loop; forwards to input::touchReport()
bool present();
}
