// RetroDesk – drawing to the display.
//
// The whole picture is described by a "scene" function that draws everything inside the
// canvas clip (desktop, windows, taskbar, menus). screen::paint(rect) runs the scene for that
// rectangle and sends the result to the display.
//  * Boards with PSRAM keep a full frame buffer: the scene draws into it and moving the mouse
//    only re-sends pixels.
//  * Boards without PSRAM (ESP32-C6) render each rectangle in horizontal strips into two small
//    buffers (one is sent by DMA while the next one is drawn).
// The mouse cursor and the window-drag outline are overlays: they are never part of the scene.
#pragma once
#include "canvas.h"

enum CursorShape : uint8_t { CURSOR_ARROW, CURSOR_MOVE, CURSOR_BUSY, CURSOR_HAND };
typedef void (*SceneFn)(Canvas &c);

namespace screen {
bool begin(int w, int h, bool allowFrameBuffer);
bool hasFrameBuffer();
int width();
int height();
void setScene(SceneFn fn);
void paint(const Rect &r);                 // redraw an area (scene + overlays) and send it
void moveCursor(int x, int y);
void setCursor(CursorShape s);
void showCursor(bool on);
bool cursorVisible();
Rect cursorRect();
void setOutline(const Rect &r);            // dotted rectangle (window drag); empty = none
uint32_t paintedPixels();                  // statistics
}  // namespace screen
