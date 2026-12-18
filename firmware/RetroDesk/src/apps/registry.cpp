// RetroDesk – list of all apps. Apps with create = nullptr are planned for the next steps
// and are shown greyed out in the Start menu.
#include "../core/window/app.h"
#include <string.h>

App *create_about();
App *create_calculator();
App *create_sysinfo();
App *create_settings();
App *create_files();
App *create_wifi();
App *create_textedit();
App *create_startup();
App *create_saver();
App *create_paint();
App *create_sheet();
App *create_mines();
App *create_breakout();
App *create_shooter();
App *create_vscript();
App *create_browser();
App *create_imageview();
App *create_fliptimer();
App *create_level();
App *create_marble();
App *create_tuner();
App *create_noise();
App *create_pet();
App *create_alarm();
App *create_music();
App *create_radio();
App *create_recorder();
App *create_transfer();
App *create_update();
App *create_streampad();

static const AppInfo APPS[] = {
    // id          title            group             icon            create             w    h    single resizable
    {"mines",    "Minesweeper",   GROUP_GAMES,      &ICON_MINE,     create_mines,      300, 356, true,  false},
    {"breakout", "Breakout",      GROUP_GAMES,      &ICON_BREAKOUT, create_breakout,   360, 380, true,  false},
    {"shooter",  "Star Shooter",  GROUP_GAMES,      &ICON_SHOOTER,  create_shooter,    360, 380, true,  false},
    {"marble",   "Marble",        GROUP_GAMES,      &ICON_MARBLE,   create_marble,     380, 360, true,  false},
    {"pet",      "Pixel the Pet", GROUP_GAMES,      &ICON_PET,      create_pet,        380, 430, true,  false},
    {"flip",     "FlipTimer",     GROUP_UTILITIES,  &ICON_TOMATO,   create_fliptimer,  380, 400, true,  false},
    {"alarm",    "Alarm Clock",   GROUP_UTILITIES,  &ICON_ALARM,    create_alarm,      400, 360, true,  false},
    {"level",    "Level",         GROUP_UTILITIES,  &ICON_LEVEL,    create_level,      360, 380, true,  false},
    {"pad",      "StreamPad",     GROUP_UTILITIES,  &ICON_STREAMPAD,create_streampad,  440, 380, true,  false},
    {"calc",     "Calculator",    GROUP_UTILITIES,  &ICON_CALC,     create_calculator, 264, 330, false, false},
    {"text",     "Text Edit",     GROUP_UTILITIES,  &ICON_TEXT,     create_textedit,   460, 400, false, false},
    {"sheet",    "Sheet",         GROUP_UTILITIES,  &ICON_SHEET,    create_sheet,      460, 380, false, false},
    {"files",    "Files",         GROUP_UTILITIES,  &ICON_FOLDER,   create_files,      440, 380, false, false},
    {"browser",  "Web",           GROUP_UTILITIES,  &ICON_GLOBE,    create_browser,    470, 420, true,  false},
    {"vscript",  "VScript",       GROUP_UTILITIES,  &ICON_SCRIPT,   create_vscript,    460, 360, true,  false},
    {"paint",    "Paint",         GROUP_MEDIA,      &ICON_PAINT,    create_paint,      470, 372, true,  false},
    {"pictures", "Pictures",      GROUP_MEDIA,      &ICON_IMAGE,    create_imageview,  460, 400, true,  false},
    {"tuner",    "Tuner",         GROUP_MEDIA,      &ICON_TUNER,    create_tuner,      400, 420, true,  false},
    {"noise",    "Noise Meter",   GROUP_MEDIA,      &ICON_NOISE,    create_noise,      440, 380, true,  false},
    {"music",    "Music",         GROUP_MEDIA,      &ICON_MUSIC,    create_music,      440, 380, true,  false},
    {"radio",    "Internet Radio",GROUP_MEDIA,      &ICON_RADIO,    create_radio,      440, 380, true,  false},
    {"recorder", "Recorder",      GROUP_MEDIA,      &ICON_RECORDER, create_recorder,   440, 380, true,  false},
    {"system",   "System",        GROUP_SYSTEM,     &ICON_COMPUTER, create_sysinfo,    372, 340, true,  false},
    {"settings", "Settings",      GROUP_SYSTEM,     &ICON_GEAR,     create_settings,   380, 400, true,  false},
    {"wifi",     "Wi-Fi",         GROUP_SYSTEM,     &ICON_WIFI,     create_wifi,       400, 380, true,  false},
    {"transfer", "Wi-Fi Transfer",GROUP_SYSTEM,     &ICON_TRANSFER, create_transfer,   420, 330, true,  false},
    {"update",   "System Update", GROUP_SYSTEM,     &ICON_UPDATE,   create_update,     400, 330, true,  false},
    {"startup",  "Startup",       GROUP_SYSTEM,     &ICON_STARTUP,  create_startup,    320, 360, true,  false},
    {"saver",    "Screen Saver",  GROUP_SYSTEM,     &ICON_SAVER,    create_saver,      360, 270, true,  false},
    {"about",    "About",         GROUP_HIDDEN,     &ICON_ABOUT,    create_about,      440, 272, true,  false},
};

namespace apps {
const AppInfo *list(int &count) {
  count = sizeof(APPS) / sizeof(APPS[0]);
  return APPS;
}
const AppInfo *find(const char *id) {
  for (const AppInfo &a : APPS)
    if (!strcmp(a.id, id)) return &a;
  return nullptr;
}
const char *groupName(AppGroup g) {
  static const char *N[] = {"Games", "Utilities", "Media", "System", ""};
  return N[g < GROUP_COUNT ? g : GROUP_HIDDEN];
}
const Icon *groupIcon(AppGroup g) {
  switch (g) {
    case GROUP_GAMES: return &ICON_GAMES;
    case GROUP_UTILITIES: return &ICON_CALC;
    case GROUP_MEDIA: return &ICON_MUSIC;
    case GROUP_SYSTEM: return &ICON_COMPUTER;
    default: return &ICON_ABOUT;
  }
}
}  // namespace apps
