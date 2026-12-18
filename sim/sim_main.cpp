#include "../firmware/RetroDesk/src/core/audio/sound.h"
#include "../firmware/RetroDesk/src/core/system/motion.h"
#include <string>
#include <algorithm>
#include <dirent.h>
// RetroDesk simulator – scripted scenario that drives the real window manager and apps
// with fake mouse input and saves screenshots (shots/*.ppm).
#include "../firmware/RetroDesk/src/core/gfx/display.h"
#include "../firmware/RetroDesk/src/core/gfx/screen.h"
#include "../firmware/RetroDesk/src/core/input/input.h"
#include "../firmware/RetroDesk/src/core/window/wm.h"
#include "../firmware/RetroDesk/src/core/system/boot.h"
#include "../firmware/RetroDesk/src/core/system/platform.h"
#include "../firmware/RetroDesk/src/core/system/desktop_main.h"
#include <cstdio>
#include <cstring>
#include <vector>
#include <math.h>
#include "../firmware/RetroDesk/src/core/system/net.h"

extern uint32_t simClock;
extern float simTilt[3], simMicHz, simMicLevel;
void simSave(const char *path);

static int mx = 300, my = 225;
static const char *prefix = "";
static void frame(int n = 1) {
  for (int i = 0; i < n; i++) {
    simClock += 16;
    desktop::loopOnce();
  }
}
static void moveTo(int x, int y) {   // relative reports, like a real mouse
  input::warp(x, y);
  input::mouseReport(0, 0, input::buttons(), 0);
  mx = x;
  my = y;
  // generate a move event at the exact spot
  input::mouseReport(1, 0, input::buttons(), 0);
  input::warp(x, y);
  input::mouseReport(0, 0, input::buttons(), 0);
  frame();
}
static void press(int b) {
  input::mouseReport(0, 0, input::buttons() | b, 0);
  frame();
}
static void release(int b) {
  input::mouseReport(0, 0, input::buttons() & ~b, 0);
  frame();
}
static void click(int x, int y, int b = BTN_LEFT) {
  moveTo(x, y);
  press(b);
  release(b);
}
static void dbl(int x, int y) {
  click(x, y);
  click(x, y);
}
static void shot(const char *name) {
  frame(2);
  char p[128];
  snprintf(p, sizeof(p), "shots/%s%s.ppm", prefix, name);
  simSave(p);
  printf("saved %s\n", p);
}

bool simC6 = false;
extern int SIM_W, SIM_H;

void vscript_run(const char *path);
void imageview_open(const char *path);
void browser_open(const char *url);
// Stress test: open every file of a folder in Web, scroll it and click around (run with ASan).
static int webfuzz(const char *dir) {
  std::vector<std::string> files;
  if (DIR *d = opendir(dir)) {
    while (dirent *e = readdir(d))
      if (e->d_name[0] != '.') files.push_back(std::string(dir) + "/" + e->d_name);
    closedir(d);
  }
  std::sort(files.begin(), files.end());
  int k = 0;
  for (auto &f : files) {
    std::string u = "file://" + f;
    browser_open(u.c_str());
    frame(2);
    Window *w = wm::windows().empty() ? nullptr : wm::windows().back();
    if (!w) continue;
    Rect c = w->client();
    for (int i = 0; i < 6; i++) {
      moveTo(c.x + 20 + (i * 67) % (c.w - 40), c.y + 60 + (i * 41) % (c.h - 100));
      input::mouseReport(0, 0, input::buttons(), (k + i) % 3 == 0 ? 1 : -1);
      frame();
    }
    click(c.x + 40 + (k * 13) % 300, c.y + 70 + (k * 29) % 250);   // maybe a link
    frame(10);
    if (++k % 50 == 0) printf("%d pages\n", k);
  }
  printf("webfuzz done: %d pages\n", k);
  return 0;
}

// Render every sound effect into a WAV file (to listen to them on the PC)
static int soundsWav(const char *path) {
  snd::begin();
  snd::setVolume(80);
  std::vector<int16_t> all;
  int16_t blk[160 * 2];
  for (int e = 0; e < snd::S_COUNT; e++) {
    snd::play((snd::Effect)e);
    for (int b = 0; b < 100; b++) {   // 1 s per effect
      snd::render(blk, 160);
      for (int i = 0; i < 160; i++) all.push_back(blk[i * 2]);
    }
    printf("%2d %s\n", e, snd::effectName(e));
  }
  FILE *f = fopen(path, "wb");
  uint32_t n = all.size() * 2, sr = snd::SAMPLE_RATE, br = sr * 2, v;
  uint16_t s;
  fwrite("RIFF", 1, 4, f); v = 36 + n; fwrite(&v, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
  v = 16; fwrite(&v, 4, 1, f); s = 1; fwrite(&s, 2, 1, f); fwrite(&s, 2, 1, f);
  fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); s = 2; fwrite(&s, 2, 1, f); s = 16; fwrite(&s, 2, 1, f);
  fwrite("data", 1, 4, f); fwrite(&n, 4, 1, f); fwrite(all.data(), 2, all.size(), f);
  fclose(f);
  printf("wrote %s\n", path);
  return 0;
}

// Decode an MP3 through the player engine and write what the speaker would get (mono WAV)
#include "../firmware/RetroDesk/src/core/audio/player.h"
#include "../firmware/RetroDesk/src/core/audio/recorder.h"
#include "../firmware/RetroDesk/src/core/system/fs.h"
static int mp3Wav(const char *in, const char *outPath) {
  snd::begin();
  snd::setVolume(100);
  player::playFile(in);
  std::vector<int16_t> all;
  int16_t blk[160 * 2];
  int rate = 0;
  for (int guard = 0; guard < 2000000; guard++) {
    player::pump(1, false);
    bool last = player::state() == player::ENDED || player::state() == player::FAILED;
    while (snd::streamQueued() >= (last ? 1 : 160) || (player::state() == player::PLAYING && snd::streamQueued() >= 4000)) {
      rate = snd::outputRate();
      int q = snd::streamQueued();
      snd::renderOut(blk, 160, rate);
      for (int i = 0; i < (q < 160 ? q : 160); i++) all.push_back(blk[i * 2]);
    }
    if (player::state() == player::ENDED || player::state() == player::FAILED) break;
  }
  player::Info pi;
  player::info(pi);
  printf("state %d  title '%s'  artist '%s'  album '%s'  %d Hz %d ch %d kbps  dur %u ms  pos %u ms  err '%s'\n", pi.state, pi.title, pi.artist, pi.album,
         pi.sampleRate, pi.channels, pi.bitrate, pi.durMs, pi.posMs, pi.error);
  FILE *f = fopen(outPath, "wb");
  uint32_t n = all.size() * 2, sr = rate ? rate : 44100, br = sr * 2, v;
  uint16_t s;
  fwrite("RIFF", 1, 4, f); v = 36 + n; fwrite(&v, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
  v = 16; fwrite(&v, 4, 1, f); s = 1; fwrite(&s, 2, 1, f); fwrite(&s, 2, 1, f);
  fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); s = 2; fwrite(&s, 2, 1, f); s = 16; fwrite(&s, 2, 1, f);
  fwrite("data", 1, 4, f); fwrite(&n, 4, 1, f); fwrite(all.data(), 2, all.size(), f);
  fclose(f);
  printf("wrote %s (%zu samples)\n", outPath, all.size());
  return 0;
}

int main(int argc, char **argv) {
  const char *only = argc > 1 ? argv[1] : nullptr;
  if (only && !strcmp(only, "mp3")) return mp3Wav(argv[2], argv[3]);
  if (only && !strcmp(only, "rectest")) {   // record PCM and ADPCM, then play both back
    snd::begin();
    for (int f = 0; f < 2; f++) {
      const char *path = f ? "/tmp/rec_adpcm.wav" : "/tmp/rec_pcm.wav";
      recorder::start(path, f ? recorder::ADPCM : recorder::PCM16, false);
      for (int i = 0; i < 100; i++) recorder::pump(1);   // 100 x 512 samples = 3.2 s
      recorder::stop();
      recorder::Status rs;
      recorder::status(rs);
      printf("%s: %u ms, %u bytes, err '%s'\n", path, rs.ms, rs.bytes, rs.error);
      char out[64];
      snprintf(out, sizeof(out), "/tmp/rec_play%d.wav", f);
      mp3Wav(path, out);
    }
    return 0;
  }
  if (only && !strcmp(only, "playertest")) {   // seek, end of file, radio titles, a non-MP3 stream
    snd::begin();
    player::Info pi;
    player::playFile("sim_sd/Music/Pixel Sunrise.mp3");
    player::pump(200);
    player::seek(0.5f);
    player::pump(3);
    player::info(pi);
    printf("after seek: pos %u of %u ms\n", pi.posMs, pi.durMs);
    for (int i = 0; i < 20000 && player::state() != player::ENDED; i++) player::pump(1);
    player::info(pi);
    printf("end: state %d pos %u ended-flag %d\n", pi.state, pi.posMs, player::takeEnded());
    player::playUrl("http://sim/radio", "");
    for (int i = 0; i < 3000; i++) player::pump(1);
    player::info(pi);
    printf("radio: state %d station '%s' title '%s' buffer %d%%\n", pi.state, pi.station, pi.title, pi.bufferPct);
    player::playUrl("http://sim/aac", "AAC test");
    player::pump(5);
    player::info(pi);
    printf("aac: state %d err '%s'\n", pi.state, pi.error);
    player::stop();
    player::pump(2);
    printf("stopped: state %d streaming %d\n", player::state(), snd::streaming());
    return 0;
  }
  if (only && !strcmp(only, "sounds")) return soundsWav(argc > 2 ? argv[2] : "shots/sounds.wav");
  if (only && (!strcmp(only, "c6") || !strcmp(only, "webfuzz"))) {   // ESP32-C6 board: 480x480, no frame buffer (strip rendering)
    simC6 = true;
    SIM_W = SIM_H = 480;
    prefix = "c6_";
  }
  display::begin();
  screen::begin(display::width(), display::height(), !simC6);
  if (only && !strcmp(only, "webfuzz")) {
    boot::begin();
    boot::finish();
    wm::begin(12, true);
    return webfuzz(argv[2]);
  }
  // Boot screen
  boot::begin();
  if (simC6) boot::step("RAM", true, "231 KB free");
  else boot::step("PSRAM", true, "8192 KB, frame buffer");
  simClock += 40;
  boot::step("Display", true, simC6 ? "480x480" : "600x450");
  simClock += 120;
  boot::step("Clock", true, "RTC");
  boot::step("Settings", true, "NVS");
  simClock += 230;
  boot::step("Touch", true, simC6 ? "CST9220" : "FT6336");
  simClock += 310;
  boot::step("SD card", true, "SDHC, 15193 MB");
  boot::step("Battery", true, "78% (3.98 V)");
  snd::begin();
  boot::step("Sound", true, "speaker + microphone");
  motion::begin();
  boot::step("Motion", true, "QMI8658");
  simClock += 90;
  boot::step("Bluetooth", true, "looking for a mouse");
  boot::progress(85);
  simClock += 20;
  boot::step("Wi-Fi", true, "Dom_5G");
  boot::step("Desktop", true, "RetroDesk 0.7.0");
  boot::progress(100);
  shot("01_boot");
  screen::showCursor(true);

  if (only && !strcmp(only, "modern")) {
    plat::setInt("theme", 1);
    prefix = "modern_";
  }
  desktop::applySavedSettings();
  input::begin(SIM_W, SIM_H);
  input::setMouseState(input::MOUSE_CONNECTED, "Logitech M240");
  wm::begin(simC6 ? 12 : 0, simC6);
  frame(3);
  moveTo(320, 200);
  shot("02_desktop");

  // Open calculator from the desktop (double click on its icon) and type 12 × 3 =
  dbl(54, 118);
  frame(2);
  shot("03_calc_open");
  Window *w = wm::active();
  if (w) {
    Rect c = w->client();
    auto key = [&](int col, int row) {
      int gx = 10, gy = 92, gap = 6;
      int bw = (c.w - 2 * gx - 3 * gap) / 4, bh = (c.h - gy - 10 - 4 * gap) / 5;
      click(c.x + gx + col * (bw + gap) + bw / 2, c.y + gy + row * (bh + gap) + bh / 2);
    };
    key(0, 3);   // 1
    key(1, 3);   // 2
    key(3, 1);   // ×
    key(2, 3);   // 3
    key(3, 4);   // =
    // drag the calculator to the right
    moveTo(w->frame.x + 80, w->frame.y + 14);
    printf("drag start at %d,%d frame %d,%d\n", input::x(), input::y(), w->frame.x, w->frame.y);
    press(BTN_LEFT);
    moveTo(w->frame.x + 160, w->frame.y + 30);
    moveTo(simC6 ? 300 : 380, 40);
    if (simC6) shot("04a_drag_outline");
    printf("after move frame %d,%d pointer %d,%d btn %d\n", w->frame.x, w->frame.y, input::x(), input::y(), input::buttons());
    release(BTN_LEFT);
  }
  shot("04_calc_moved");

  // Start menu -> System -> System
  click(40, SIM_H - 18);
  moveTo(100, SIM_H - 258);   // hover "Utilities"
  moveTo(110, SIM_H - 257);
  frame(2);
  shot("05_start_menu");
  wm::closeMenus();
  wm::openById("system");
  frame(2);
  shot("06_system");
  wm::openById("settings");
  frame(2);
  shot("07_settings");
  // Right click on the desktop
  wm::minimize(wm::active());
  frame();
  wm::minimize(wm::active());
  frame();
  click(SIM_W - 40, 250, BTN_RIGHT);
  moveTo(SIM_W - 100, 290);
  shot("08_context_menu");
  wm::closeMenus();
  wm::openById("about");
  shot("09_about");
  // Step 2: Files, dialogs with the keyboard, Wi-Fi
  for (Window *x : std::vector<Window *>(wm::windows())) wm::close(x);
  frame();
  Window *f = wm::openById("files");
  frame(2);
  Rect fc = f->client();
  click(fc.x + 60, fc.y + 76 + 2 + 1 * 30 + 15);   // select "Music"
  shot("10_files");
  dbl(fc.x + 60, fc.y + 76 + 2 + 1 * 30 + 15);     // open "Music"
  click(fc.x + 60, fc.y + 76 + 2 + 0 * 30 + 15);   // select the mp3
  shot("11_files_music");
  click(fc.x + 6 + 5 * 44 + 16 + 20, fc.y + 20);   // Rename
  frame(2);
  shot("12_rename_keyboard");
  for (Window *x : std::vector<Window *>(wm::windows())) wm::close(x);
  Window *wf = wm::openById("wifi");
  frame(3);
  Rect wc = wf->client();
  click(wc.x + 120, wc.y + 112 + 2 + 0 * 34 + 17);   // "Dom_5G" -> password dialog
  frame(2);
  shot("13_wifi_password");
  for (Window *x : std::vector<Window *>(wm::windows())) if (x != wf) wm::close(x);
  net::connect("Dom_5G", "x");
  frame(40);
  shot("14_wifi_connected");
  // Step 3: the new apps, one by one
  auto only1 = [](const char *id, const char *name, int ticks) -> Window * {
    for (Window *x : std::vector<Window *>(wm::windows())) wm::close(x);
    frame();
    Window *w = wm::openById(id);
    frame(ticks);
    shot(name);
    return w;
  };
  only1("text", "15_textedit", 3);
  Window *pw = only1("paint", "16_paint", 2);
  {
    Rect pc = pw->client();
    // draw a few strokes with the pen
    moveTo(pc.x + 120, pc.y + 120);
    press(BTN_LEFT);
    for (int i = 0; i < 30; i++) moveTo(pc.x + 120 + i * 6, pc.y + 120 + (i % 10) * 6);
    release(BTN_LEFT);
    shot("16b_paint_drawn");
  }
  only1("sheet", "17_sheet", 2);
  only1("mines", "18_minesweeper", 2);
  only1("breakout", "19_breakout", 10);
  only1("shooter", "20_shooter", 20);
  only1("vscript", "21_vscript", 2);
  for (Window *x : std::vector<Window *>(wm::windows())) wm::close(x);
  vscript_run("sim_sd/Scripts/hello.vs");
  frame(3);
  if (!wm::windows().empty()) {
    Rect hc = wm::windows().back()->client();
    click(hc.x + 150, hc.y + 90);
    click(hc.x + 200, hc.y + 120);
  }
  shot("21b_vscript_hello");
  vscript_run("sim_sd/Scripts/stars.vs");
  for (int i = 0; i < 10; i++) { simClock += 60; frame(); }
  shot("21c_vscript_stars");
  only1("startup", "22_startup", 2);
  only1("saver", "23_saver", 6);
  Window *bw = only1("browser", "24_browser_home", 3);
  {
    Rect bc = bw->client();
    click(bc.x + 40, bc.y + 224);   // "DuckDuckGo Lite" on the home page -> fake page
    frame(6);
    shot("25_browser_page");
  }
  // Pictures
  for (Window *x : std::vector<Window *>(wm::windows())) wm::close(x);
  imageview_open("sim_sd/Pictures/sunset.jpg");
  frame(4);
  shot("28_pictures_jpeg");
  {
    Window *pv = wm::windows().back();
    Rect pc = pv->client();
    const char *names[] = {"28b_pictures_png", "28c_pictures_png32", "28d_pictures_bmp24", "28e_pictures_bmp8", "28f_pictures_broken", "28g_pictures_progressive"};
    // order in the folder: broken, computer, small24, small4bit, sunset, sunset_32colors, sunset_progressive, wallpaper
    int steps[] = {-3, 2, -1, 1, -2, 6};
    (void)steps;
    // go to "computer.png" (index 1), then walk
    const char *walk[] = {"computer.png", "sunset_32colors.png", "small24.bmp", "small4bit.bmp", "broken.jpg", "sunset_progressive.jpg"};
    for (int i = 0; i < 6; i++) {
      std::string pth = std::string("sim_sd/Pictures/") + walk[i];
      imageview_open(pth.c_str());
      frame(4);
      shot(names[i]);
    }
    imageview_open("sim_sd/Pictures/sunset.jpg");
    frame(4);
    click(pc.x + 220, pc.y + 6 + 16);   // "Full" button
    frame(2);
    shot("29_pictures_full");
    click(300, 200);                     // right half: next picture
    frame(2);
    shot("29b_pictures_full_next");
    click(200, 200, BTN_RIGHT);          // back to the window
    frame(6);
    shot("29c_pictures_back");
  }
  // Step 5: apps that use the motion sensor and the microphone
  {
    auto closeAll = []() {
      for (Window *x : std::vector<Window *>(wm::windows())) wm::close(x);
      frame();
    };
    closeAll();
    Window *fw = wm::openById("flip");
    frame(2);
    Rect fc = fw->client();
    click(fc.x + 60, fc.y + 20);   // Focus
    for (int i = 0; i < 20; i++) frame(10);   // a few seconds pass
    shot("30_fliptimer");
    click(fc.x + fc.w - 60, fc.y + fc.h - 24);   // Flip mode
    simTilt[0] = 0, simTilt[1] = -1, simTilt[2] = 0;   // standing on the bottom edge
    for (int i = 0; i < 60; i++) frame();
    shot("31_flip_focus");
    simTilt[0] = -1, simTilt[1] = 0;   // right edge down: short break, picture turned
    for (int i = 0; i < 60; i++) frame();
    shot("32_flip_break");
    click(200, 200);
    simTilt[0] = 0.12f, simTilt[1] = -0.06f, simTilt[2] = 0.99f;
    closeAll();
    wm::openById("level");
    for (int i = 0; i < 30; i++) frame();
    shot("33_level");
    closeAll();
    simTilt[0] = -0.35f, simTilt[1] = -0.05f, simTilt[2] = 0.93f;
    wm::openById("marble");
    for (int i = 0; i < 60; i++) frame();
    shot("34_marble");
    closeAll();
    simMicHz = 111.5f;   // a slightly sharp A string
    wm::openById("tuner");
    for (int i = 0; i < 40; i++) frame();
    shot("35_tuner");
    {
      Window *tw = wm::windows().back();
      Rect tc = tw->client();
      click(tc.x + 170, tc.y + 20);   // Metronome tab
      click(tc.x + tc.w / 2, tc.y + tc.h - 30);   // Start
      for (int i = 0; i < 30; i++) frame();
      shot("36_metronome");
    }
    closeAll();
    simMicHz = 300, simMicLevel = 0.05f;
    wm::openById("noise");
    for (int i = 0; i < 200; i++) {
      simMicLevel = 0.02f + 0.3f * (float)(i % 50) / 50.0f;
      frame(4);
    }
    shot("37_noise");
    closeAll();
    {
      int64_t born = (int64_t)time(nullptr) - 2 * 86400 - 3600;
      plat::setInt("petBornH", (int32_t)(born >> 20)), plat::setInt("petBornL", (int32_t)(born & 0xFFFFF));
      int64_t lastE = (int64_t)time(nullptr) - 3 * 3600;
      plat::setInt("petLastH", (int32_t)(lastE >> 20)), plat::setInt("petLastL", (int32_t)(lastE & 0xFFFFF));
      plat::setInt("petPoop", 1);
      plat::setStr("petName", "Bajt");
    }
    Window *pw2 = wm::openById("pet");
    for (int i = 0; i < 10; i++) frame();
    shot("38_pet");
    {
      Rect pc = pw2->client();
      int w = (pc.w - 8 - 24) / 5;
      click(pc.x + 4 + w / 2, pc.y + pc.h - 24);   // Feed
      for (int i = 0; i < 20; i++) frame();
      shot("38b_pet_eating");
    }
    closeAll();
    Window *aw = wm::openById("alarm");
    frame(2);
    {
      Rect ac = aw->client();
      click(ac.x + 60, ac.y + 24);   // alarm on
      frame(2);
      shot("39_alarm");
      click(ac.x + ac.w - 50, ac.y + ac.h - 26);   // Test: 20-second sunrise
      for (int i = 0; i < 300; i++) frame(2);      // ~10 s
      shot("40_sunrise");
      for (int i = 0; i < 400; i++) frame(2);      // past 20 s: ringing
      shot("41_ringing");
      click(240, 240);
      frame(4);
      shot("42_good_morning");
      click(240, 240);
      frame(4);
    }
    closeAll();
  }
  // Step 6: Music and Internet Radio
  {
    auto closeAll = []() {
      for (Window *x : std::vector<Window *>(wm::windows())) wm::close(x);
      frame();
    };
    auto run = [](int n) {
      for (int i = 0; i < n; i++) {
        player::pump(6);
        frame();
      }
    };
    closeAll();
    remove("sim_sd/radio.txt");
    Window *mw = wm::openById("music");
    frame(2);
    Rect mc = mw->client();
    click(mc.x + 120, mc.y + 212 + 2 + 2 * 30 + 15);   // "Pixel Sunrise"
    run(140);
    shot("43_music");
    click(mc.x + 54 + 26, mc.y + 142 + 19);   // pause
    run(10);
    shot("44_music_paused");
    closeAll();
    Window *rw = wm::openById("radio");
    frame(2);
    Rect rc = rw->client();
    shot("45_radio_favourites");
    click(rc.x + 120, rc.y + 188 + 2 + 16);   // first favourite
    run(60);
    shot("46_radio_buffering");
    run(400);
    shot("47_radio_playing");
    click(rc.x + 6 + (rc.w - 12) / 4 + 40, rc.y + 154 + 15);   // "Poland" tab
    run(10);
    shot("48_radio_poland");
    click(rc.x + 120, rc.y + 188 + 2 + 16);   // "Radio Kosmos"
    run(300);
    click(rc.x + 66 + 23, rc.y + 110 + 19);   // star: add to favourites
    run(4);
    click(rc.x + 40, rc.y + 154 + 15);         // "Favourites" tab
    run(4);
    shot("49_radio_star");
    closeAll();
    run(20);
    remove("sim_sd/radio.txt");
  }
  // Step 7: Recorder, Wi-Fi Transfer, System Update, StreamPad
  {
    auto closeAll = []() {
      for (Window *x : std::vector<Window *>(wm::windows())) wm::close(x);
      frame();
    };
    auto recRun = [](int n) {
      for (int i = 0; i < n; i++) {
        recorder::pump(2);
        frame();
      }
    };
    closeAll();
    fsx::removeAll("sim_sd/Recordings");
    remove("sim_sd/streampad.txt");
    Window *rw = wm::openById("recorder");
    frame(2);
    Rect rc = rw->client();
    shot("50_recorder_empty");
    simMicHz = 180;
    simMicLevel = 0.5f;
    click(rc.x + 6 + 32, rc.y + 124 + 23);   // record
    for (int i = 0; i < 90; i++) {
      simMicLevel = 0.15f + 0.45f * (float)fabs(sin(i * 0.21));   // speech-like level changes
      recRun(1);
    }
    shot("51_recorder_recording");
    click(rc.x + 6 + 32, rc.y + 124 + 23);   // stop
    frame(2);
    click(rc.x + 6 + 32, rc.y + 124 + 23);   // a second, short one
    recRun(30);
    click(rc.x + 6 + 32, rc.y + 124 + 23);
    frame(2);
    shot("52_recorder_list");
    simMicHz = 110;
    simMicLevel = 0.25f;
    closeAll();
    wm::openById("transfer");
    frame(3);
    shot("53_transfer");
    closeAll();
    Window *uw = wm::openById("update");
    frame(2);
    Rect uc = uw->client();
    click(uc.x + 14 + 85, uc.y + 86 + 17);   // check
    frame(3);
    shot("54_update");
    closeAll();
    Window *pw = wm::openById("pad");
    frame(2);
    Rect pc = pw->client();
    shot("55_streampad_media");
    click(pc.x + 6 + (pc.w - 12) / 5 + 30, pc.y + 40 + 15);   // "Meetings"
    frame(2);
    shot("56_streampad_meetings");
    click(pc.x + 6 + 4 * (pc.w - 12) / 5 + 30, pc.y + 40 + 15);   // own page from streampad.txt
    frame(2);
    shot("57_streampad_custom");
    closeAll();
    fsx::removeAll("sim_sd/Recordings");
    remove("sim_sd/streampad.txt");
  }
  for (Window *x : std::vector<Window *>(wm::windows())) wm::close(x);
  frame(2);
  shot("26_desktop_all");
  wm::startSaver(0);
  for (int i = 0; i < 30; i++) frame();
  shot("27_starfield");
  return 0;
}
