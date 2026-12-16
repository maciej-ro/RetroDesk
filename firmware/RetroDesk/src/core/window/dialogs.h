// RetroDesk – standard dialogs: question (Yes/No) and text input with the on-screen keyboard.
// Callbacks run after the dialog has closed. If they refer to another window, look it up
// with wm::findWindow(id) – it may have been closed in the meantime.
#pragma once
#include <functional>

namespace dialogs {
void confirm(const char *title, const char *text, std::function<void(bool yes)> done, const char *yes = "Yes", const char *no = "No");
void prompt(const char *title, const char *label, const char *initial, std::function<void(const char *text)> done, bool password = false);
// Pick a file on the SD card. exts = "txt,md" (empty = all files). Starts in dir (created if missing).
void openFile(const char *title, const char *dir, const char *exts, std::function<void(const char *path)> done);
// Ask for a file name in dir (".ext" is added when missing); asks before overwriting.
void saveFile(const char *title, const char *dir, const char *defName, const char *ext, std::function<void(const char *path)> done);
}
