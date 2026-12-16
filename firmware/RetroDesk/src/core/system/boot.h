// RetroDesk – boot screen: logo + list of starting components with timings
#pragma once
namespace boot {
void begin();                                   // clear the screen and draw the logo
void step(const char *name, bool ok, const char *detail = nullptr);   // one line: [ OK ] name ... 0.12 s
void progress(int pct);
void finish();                                  // short pause before the desktop
}
