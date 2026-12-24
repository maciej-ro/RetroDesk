# RetroDesk

A small retro-style desktop for ESP32 boards with an AMOLED screen: windows, a Start menu, a taskbar, themes and apps, driven by a Bluetooth mouse (or your finger on the screen). Its own window manager and its own drawing code – no LVGL.

Main board: **Waveshare ESP32-C6-Touch-AMOLED-2.16** (480×480). Also supported: Waveshare ESP32-S3-Touch-AMOLED-2.41 (600×450).

**Project website and in-browser installer (Chrome / Edge): https://maciej-ro.github.io/RetroDesk/**

![Recorder](docs/c6_51_recorder_recording.png) ![StreamPad](docs/c6_56_streampad_meetings.png)
![Music](docs/c6_43_music.png) ![Internet Radio](docs/c6_47_radio_playing.png)
![Desktop](docs/c6_26_desktop_all.png) ![FlipTimer](docs/c6_31_flip_focus.png)
![Pixel the Pet](docs/c6_38_pet.png) ![Sunrise alarm](docs/c6_40_sunrise.png)
![Tuner](docs/c6_35_tuner.png) ![Pictures](docs/c6_28_pictures_jpeg.png)
![Web](docs/c6_25_browser_page.png) ![Settings](docs/c6_07_settings.png)
![Paint](docs/c6_16b_paint_drawn.png) ![Sheet](docs/c6_17_sheet.png)
![Breakout](docs/c6_19_breakout.png) ![VScript](docs/c6_21b_vscript_hello.png)
![Files](docs/c6_10_files.png) ![Wi-Fi](docs/c6_14_wifi_connected.png)

> Screenshots come from the simulator (`sim/`), which runs the same desktop and app code on a PC.

## Status

**Step 7 (this version, 0.7.0):** recorder, files over Wi-Fi, updates over Wi-Fi, StreamPad

> **Install 0.7.0 once with the USB cable** (the web installer, `tools\flash_firmware.bat` or the Arduino IDE): the ESP32-C6 version now has a second program slot for updates (new partition table, 2 × 3 MB). Settings, the Wi-Fi password and the SD card stay. After that, new versions install over Wi-Fi.

- **Recorder** (Media) – a dictaphone: a big red button, pause, a live waveform and timer, recordings as WAV files in `Recordings` on the card, named with the date and time. **Best** quality (16-bit, 16 kHz, ~115 MB per hour) or **Long** (IMA ADPCM, ~29 MB per hour – opens in VLC, Windows and most players). **Voice only** (VOX) records only while someone speaks (it keeps the 250 ms before the voice and stops 2 s after it). Microphone **Near / Normal / Room** (24 / 30 / 36 dB). The list plays, renames and deletes recordings. Recording goes on while the window is minimized; the music stops while recording (the microphone and the speaker share the audio clocks). Music now plays WAV files too.
- **Wi-Fi Transfer** (System) – shows an address and a 6-digit code. Open the address in a browser on the computer (or `http://retrodesk.local`): browse the SD card, **upload** files (several at once, drag and drop, with progress), download, rename, delete, make folders – no more taking the card out. A second tab installs a **firmware file**. The server runs only while the window is open, and only with the code (a new one each time).
- **System Update** (System) – checks the project website for a newer version and installs it over Wi-Fi (written into the second program slot and checked before the switch, so a broken download cannot brick the board).
- **0.7.1** fixes two crashes reported in the issues: the board restarted while recording or playing from the SD card (on the C6 the card and the display share one SPI bus; background tasks now take turns with the display), and StreamPad crashed when the Bluetooth mouse search was running (its keyboard service is now registered at start-up). If you have 0.7.0, System Update installs 0.7.1 over Wi-Fi.
- **StreamPad** (Utilities) – the board as a **Bluetooth keyboard** for the computer: 12 big keys per page. Pages: **Media** (play/pause, volume, …), **Meetings** (Teams / Zoom / Meet mic, camera, hand, leave), **Desktop** (copy, paste, lock, snip, task view …), **OBS** (F13–F24 to assign in OBS hotkeys) and **your own page** from `streampad.txt` on the card (created with an example the first time: `Label | ctrl+shift+m`). Pair "RetroDesk" in the computer's Bluetooth settings.

**Step 6 (0.6.0):** music

- **Music** – an MP3 player for the SD card (the `Music` folder by default). Tap a song: the other songs of that folder become the queue. Previous / play-pause / stop / next, **shuffle**, **repeat** (all / one), a seek bar, volume, song title, artist and album from ID3 tags (also Polish letters), bitrate and sample rate, LED level meters. Plays on while the window is minimized; closing it stops the music. MP3 files opened in Files play here.
- **Internet Radio** – MP3 internet stations with the **current song title** (ICY metadata). Tabs: **Favourites** (the file `radio.txt` on the card: `Name | address` per line – created with a few stations on first start), **Poland** and **World** (the most listened MP3 stations from the free [radio-browser.info](https://www.radio-browser.info/) directory), **Search** by name. The star adds or removes the playing station. Handles redirects and `.m3u` / `.pls` playlists, buffers about 2 s, reconnects when the stream drops. AAC-only stations are not supported yet (the app says so).
- Under the hood: the fixed-point **Helix MP3 decoder** (the C6 has no FPU) in a background task that only exists while music plays; the ES8311 driver now switches its sample rate (8–48 kHz) and mixes the desktop sounds into the music; a streaming HTTP(S) client for endless streams.
- **0.6.1:** the radio kept re-buffering. Wi-Fi power saving is now off while a stream plays (it made the network too slow for 128 kbit/s), the buffer is up to 48 KB (3 s), and after a drop-out it waits for a longer cushion. When there are drop-outs the Radio window shows the buffer and the network speed, and the Serial Monitor logs `[player] network … kbit/s` every 5 s.
- The S3 2.41 board has no speaker of its own, so Music and Radio say "no speaker" there.

**Step 5 (0.5.0):** apps that use the board's motion sensor and microphone

- **FlipTimer** – a Pomodoro timer (25 / 5 / 15 min, right-click Focus for 50). **Flip mode** shows it full screen and is controlled by turning the board: standing on its bottom edge = focus, right edge = short break, left edge = long break, upside down or lying flat = pause, face down = pause and quiet; the picture turns with the board. Counts focus sessions per day.
- **Alarm Clock** with a sunrise – days of the week, snooze, and 5–30 minutes before the alarm the screen slowly turns from a night sky into a sunrise while the brightness rises. Tap = stop (then a "good morning" screen with the date), wheel / right button = snooze. Runs in the background; *Test* shows a 20-second sunrise.
- **Tuner** – a chromatic tuner from the microphone (note, cents needle, frequency, guitar strings E2–E4) and a **metronome** (30–240 BPM, 2/3/4/6 beats, accent, tap tempo).
- **Noise Meter** – approximate sound level in dB, 2-minute history, an alarm above a set level, calibration offset.
- **Pixel the Pet** – a virtual pet that hatches from an egg, gets hungry, bored, tired and messy (also while the board is off – the clock catches up), grows up over a few days and never dies: neglected, it gets sick and needs medicine. Feed, play, clean, light off for the night, pet it by clicking; shaking the board makes it dizzy.
- **Marble** – a tilt game: roll the ball through 3 mazes into the hole, avoiding traps (with the mouse when there is no motion sensor).
- **Level** – a bubble level, and the **motion sensor calibration** (lay flat, then stand on the bottom edge) used by FlipTimer, Marble and the pet.
- Drivers: **QMI8658** accelerometer and **ES7210** microphone ADC (full-duplex I2S with the speaker), a full-screen mode in the window manager for apps like FlipTimer and the alarm, new sounds (`tick`, `tock`, `alarm`, `timer`, `eat`, `happy`, `sad`, `roll`, `goal` – also in VScript).

**Step 4 (0.4.0):**

- **Pictures** – a picture viewer for the SD card: JPEG, PNG (up to 1024 px wide) and BMP; previous / next (also with the mouse wheel); **Full** shows the picture full screen at full quality (click or tap the right half = next, the left half = previous, right or middle button = back); **Slides** starts a slide show, one picture every 5 s. Pictures opened in Files open in Pictures. Pictures are decoded in bands and scaled on the fly, so this works without PSRAM too: on the C6 the window preview uses bigger pixels, while full screen is sharp.
- **Sound** through the board's speaker (ES8311 codec): a startup tune, opening / closing / minimizing windows, menus, messages, the on-screen keyboard, deleting in Files, Wi-Fi connected, and game sounds (Breakout, Star Shooter, Minesweeper). A small 8-bit-console-style synthesizer with 4 voices. In Settings: volume and a **Desktop sounds** switch (desktop sounds; games always play unless the volume is 0). VScript: `beep 440, 200` and `sound "win"`.
- **Web**: fixed the board restarting when opening pages – the download task's stack was too small for HTTPS, memory leaked on every page and "chunked" responses were not handled. A page is now limited to a third of the free memory, and the previous page is freed before the next download. Web also opens `.html` files from the card (no Wi-Fi needed).
- The boot screen shows when the previous restart was a crash (panic / watchdog / brownout).

**Step 3 (0.3.0):**

- **Web** – a light text-mode browser: HTTP and HTTPS pages downloaded in the background, headings, lists, bold text and clickable links, accented characters from HTML entities, scrolling with the wheel or a finger. The address bar takes an address or search words (DuckDuckGo Lite). Back / Home / Lite / Go buttons; **Lite** opens a heavy page through FrogFind, which simplifies it. No images, scripts or CSS – on purpose. Pages are cut at 32 KB on the C6 (no PSRAM) and 160 KB on the S3.
- **Text Edit** – a text editor with the on-screen keyboard and a cursor, New / Open / Save (files up to 16 KB), asks to save on close. Text files from Files open in it.
- **Paint** – pencil, brush, line, rectangle, filled rectangle, ellipse, fill, eraser, undo, 16 colours; saves and opens 16-colour BMPs in `/Pictures`.
- **Sheet** – a spreadsheet, A–F × 40 rows: numbers, text, formulas (`=B2*C2`, `SUM`, `AVG`, `MIN`, `MAX`, `COUNT`, `ABS`, `SQRT`, `ROUND`), CSV save and open.
- **Games**: Minesweeper, Breakout, Star Shooter.
- **VScript** – a simple scripting language of its own (`.vs` files in `/Scripts`): variables, `if/elif/else`, `while`, `for`, functions, a window to draw in, buttons, clicks and a timer. Examples in the app and in `sd_card/Scripts`.
- **Screen Saver** – Starfield, Matrix, spinning logo; idle time 1–30 min, preview.
- **Startup** – choose the apps that open after power-on.

**Step 2 (0.2.0):**

- **Files** – an SD card file manager: browse folders, copy / cut / paste (background copy with progress), rename, delete (with a question), new folder, right-click menu, wheel and scroll bar, middle button = folder up. Text files (.txt, .md, .csv, .json, .vs…) open in the text viewer.
- **Wi-Fi** – a list of networks with signal strength and a lock, the password typed on the on-screen keyboard; the network is remembered and RetroDesk connects at startup; the clock is set from the internet (NTP) and saved to the RTC. Wi-Fi icon in the tray.
- **On-screen keyboard** (letters, Polish characters, symbols) and dialogs: Yes/No question, text input.
- New logo.

**Step 1 (0.1.0)** – a working desktop:

- boot screen with the logo and a list of started components with timings,
- desktop with icons (double-click opens an app),
- windows: title bar, moving, minimizing, closing, active/inactive,
- taskbar: Start, buttons for open windows (click = restore/minimize, right-click = menu), mouse state, battery, clock,
- Start menu with Games / Utilities / Media / System groups (submenus),
- desktop context menu (right button): theme, arrange windows, minimize all,
- themes: **Retro grey**, **Dark modern**, **Custom** (pick desktop and window colours),
- Bluetooth LE mouse: automatic pairing, left/right button, wheel, **middle = close window / back**, pointer acceleration,
- touch as a backup pointer (tap = left button),
- apps: **Calculator**, **System** (CPU, RAM, PSRAM, temperature, battery, SD card, mouse), **Settings** (theme, brightness, volume, pointer speed, "forget mouse"), **About**.

What comes next: [docs/ROADMAP.md](docs/ROADMAP.md).

**Testing status:** version 0.3 runs on the C6 board (desktop, apps, games). What is new in 0.4.0–0.6.0 (sound, microphone, motion sensor, Pictures, Music, Radio, the new apps) has been checked in the simulator and is waiting for a test on the board. The S3 2.41 build compiles but has not been tested yet. If something goes wrong, look at the log in the Serial Monitor (115200).

## Hardware

| | ESP32-C6-Touch-AMOLED-2.16 (default) | ESP32-S3-Touch-AMOLED-2.41 |
|---|---|---|
| Screen | 2.16" AMOLED 480×480 (CO5300, QSPI) | 2.41" AMOLED 600×450 landscape (RM690B0, QSPI) |
| CPU | 1 RISC-V core, 160 MHz | 2 Xtensa cores, 240 MHz |
| Memory | 512 KB SRAM, **no PSRAM** → drawing in bands | 8 MB PSRAM → full frame buffer |
| Touch | CST9220 | FT6336 |
| Power | AXP2101 (battery, display reset) | battery ADC |
| Card | TF in SPI mode, sharing the bus with the display (`/sd`) | TF in SPI mode (`/sd`) |
| Sound | ES8311 + speaker (I2C 0x18, I2S: MCLK 19, BCLK 20, WS 22, DOUT 23) | no sound yet (MAX98357A planned) |
| Microphone | ES7210 (I2C 0x40, I2S DIN 21) | – |
| Motion | QMI8658 accelerometer (I2C 0x6B) | – |

Mouse: any **Bluetooth LE** mouse (the ESP32-C6 and ESP32-S3 have no Bluetooth Classic), e.g. Logitech M240, Pebble M350s.

Board selection: `firmware/RetroDesk/src/config/board.h` – when compiling for the ESP32-C6 the 2.16 board is picked automatically, for the ESP32-S3 the 2.41 V1 board (for V2 define `RD_BOARD_AMOLED_241_V2`). Another board is added in the same file and in `drivers/`.

### What no PSRAM on the ESP32-C6 means
A 480×480 image would take 450 KB – almost all of the C6's memory. So on the C6 RetroDesk keeps no image in memory: every changed area is redrawn in bands of 24 lines (two 23 KB buffers – one is being sent to the display while the other is drawn). Windows move like in old systems: a dotted outline follows the pointer and the window jumps there when you release the button. Music and the radio use about 70–120 KB while they play (decoder, buffers, the TLS session for https streams) and give it back when they stop.

## Flashing the ready-made firmware

Easiest: open https://maciej-ro.github.io/RetroDesk/#install in Chrome or Edge on a computer and click **Install RetroDesk**. Without the browser:

1. Connect the board with a USB-C cable (RetroDesk replaces whatever is on the board now).
2. Windows: run `tools\flash_firmware.bat` – it flashes the **ESP32-C6 2.16** version (and installs `esptool` itself). For the S3 2.41 V1 board: `tools\flash_firmware.bat s3`.
   Other systems: `esptool --chip esp32c6 write-flash 0x0 release/bootloader.bin 0x8000 release/partitions.bin 0xe000 release/boot_app0.bin 0x10000 release/RetroDesk.bin`.
3. If the board does not respond: hold BOOT, press PWR (or RESET), release BOOT and try again.

`release/` – ESP32-C6 2.16, `release/esp32s3_amoled241/` – ESP32-S3 2.41 V1. For S3 V2 build the firmware yourself (below).

## First start – the mouse

1. Put the mouse in pairing mode (usually by holding the Bluetooth / Easy-Switch button).
2. RetroDesk looks for a mouse all the time – the mouse icon in the tray blinks while searching.
3. Once connected the icon is in colour and the mouse name shows in *Settings* and *System*. The pairing is remembered: after power-off the mouse reconnects by itself.
4. To connect another mouse, use **Settings → Forget mouse**.

## Building

### Arduino IDE
1. Install **esp32 by Espressif Systems** version **3.x** (Boards Manager).
2. Install the libraries (Library Manager):
   - **NimBLE-Arduino** (h2zero) – 2.x (tested with 2.6.0),
   - **XPowersLib** (lewisxhe) – 0.3.x (C6 board),
   - **GFX Library for Arduino** (moononournation) – 1.7.0 (S3 board).
3. Open `firmware/RetroDesk/RetroDesk.ino`.
4. Board settings:
   - **ESP32-C6 2.16:** *ESP32C6 Dev Module*, Flash Size **16MB**, USB CDC On Boot **Enabled**. The partition table comes from `firmware/RetroDesk/partitions.csv` (2 × 3 MB program slots for updates over Wi-Fi + 9.9 MB FAT), whatever the Partition Scheme menu says – Flash Size must be 16MB.
   - **ESP32-S3 2.41:** *ESP32S3 Dev Module*, PSRAM **OPI PSRAM**, Flash Size **16MB**, Partition Scheme **16M Flash (3MB APP/9.9MB FATFS)**, USB CDC On Boot **Enabled**. For V2 define `RD_BOARD_AMOLED_241_V2` in `src/config/board.h`.

### PlatformIO
```
pio run -e c6_amoled216 -t upload      # or amoled241_v1 / amoled241_v2
```
(`platformio.ini` is in the root folder; the configuration is prepared but has not been built with PlatformIO yet).

### Simulator (Linux/macOS, g++)
```
sim/build.sh c6         # C6 board: 480×480, drawing in bands
sim/build.sh            # S3 board: 600×450, Retro theme
sim/build.sh modern     # S3 board, Dark modern theme
```
Runs the real desktop code with a scripted mouse and saves screenshots to `sim/shots/`.

## Required libraries

| Library | Used for | License |
|---|---|---|
| esp32 Arduino core 3.x | FreeRTOS, Wi-Fi, SD, NVS, esp_lcd | LGPL-2.1 / Apache-2.0 |
| NimBLE-Arduino 2.x | Bluetooth LE (HID mouse host) | Apache-2.0 |
| XPowersLib 0.3.x | AXP2101 PMIC (C6 board) | MIT |
| GFX Library for Arduino 1.7.0 | RM690B0 panel driver (S3 board) | BSD |
| JPEGDEC 1.8.5, PNGdec 1.1.7 (Larry Bank) | JPEG and PNG decoding – **bundled** in `src/third_party`, nothing to install | Apache-2.0 (+ zlib) |
| Helix MP3 decoder (RealNetworks, via pschatzmann/arduino-libhelix) | MP3 decoding in fixed point – **bundled** in `src/third_party/helix_mp3` | RPSL / RCSL |

## Layout

```
RetroDesk/
├─ firmware/RetroDesk/
│  ├─ RetroDesk.ino            startup (boot screen) and the main loop
│  └─ src/
│     ├─ config/               board.h (pins, board selection), version.h
│     ├─ core/
│     │  ├─ gfx/               canvas (RGB565 drawing), fonts, screen (buffer or bands + cursor), image (JPEG/PNG/BMP)
│     │  ├─ audio/             sound synthesizer (4 voices) and effects
│     │  ├─ window/            window manager, app.h (app API)
│     │  ├─ input/             event queue, pointer acceleration
│     │  ├─ ui/                themes, buttons, sliders, icons
│     │  └─ system/            boot screen, platform (NVS, time), files (fs), Wi-Fi (net), motion
│     ├─ drivers/
│     │  ├─ board_c6/          ESP32-C6 2.16 board: CO5300 display, touch, AXP2101, RTC, card
│     │  ├─ display/           RM690B0 AMOLED (S3 board)
│     │  ├─ wifi/              Wi-Fi + NTP time
│     │  ├─ bt/                BLE mouse + HID descriptor parser
│     │  ├─ touch/             FT6336
│     │  ├─ sd/                SD card (SPI)
│     │  ├─ power/             battery, PCF85063 RTC, IO expander
│     │  ├─ audio/             ES8311 speaker + ES7210 microphone, I2S (C6 board)
│     │  └─ motion/            QMI8658 accelerometer (C6 board)
│     ├─ third_party/          JPEGDEC, PNGdec and Helix MP3 decoders
│     └─ apps/                 fliptimer, alarm, tuner, noise, pet, level, imageview, browser, textedit, paint, sheet, games, vscript, saver, startup,
│                              files, viewer, wifi, calculator, sysinfo, settings, about, registry.cpp
├─ sim/                        PC simulator (the same core/apps files)
├─ sd_card/                    sample files for the card: VScript scripts, pictures, CSV
├─ tools/                      fontgen.py (font generator), flash_firmware.bat
├─ release/                    ready-to-flash files
├─ website/                    project website (GitHub Pages, in-browser installer)
└─ docs/                       screenshots, ROADMAP.md
```

## How it works

- **FreeRTOS tasks:** Bluetooth (NimBLE) and mouse handling have their own tasks; the desktop runs in `loop()`: events → window manager → drawing, about 60 frames per second. On the S3 Bluetooth and the desktop run on separate cores; the C6 has one core.
- **Drawing:** the whole picture is described by one "scene" function (desktop → windows from the bottom → taskbar → menus), which draws only what lies inside a given rectangle. Every change marks a "dirty" rectangle, which is redrawn and sent to the display in bands of 24 lines. On the S3 the scene first goes to a full buffer in PSRAM; on the C6 it goes straight into small bands.
- The **pointer** and the outline of a moving window are not part of the scene – they are added only when the image is sent to the display.
- **Mouse:** the BLE task looks for a device with the HID service, pairs ("just works", remembered), reads the *report map* and uses its own parser to find where the buttons, X, Y and wheel are in the report (it also works with 12/16-bit mice such as Logitech). Reports go into the event queue; movements are merged so the pointer does not lag behind.
- **Fonts:** Inter (interface), VT323 (terminal/boot), Silkscreen (pixel) – converted by `tools/fontgen.py` into 4-bit anti-aliased bitmaps; they include Polish characters.

### Your own app

```cpp
#include "../../core/window/app.h"

class HelloApp : public App {
  int clicks = 0;
 public:
  void onDraw(Canvas &c, const Rect &s) override {
    c.fillRect(s, theme::cur.face);
    char b[32];
    snprintf(b, sizeof(b), "Clicks: %d", clicks);
    c.textAligned(s, b, font_big, theme::cur.text);
  }
  void onMouse(const InputEvent &e, int x, int y) override {
    if (e.type == EV_DOWN) { clicks++; invalidate(); }
  }
};
App *create_hello() { return new HelloApp(); }
```
Then one line in `apps/registry.cpp`: `{"hello", "Hello", GROUP_UTILITIES, &ICON_ABOUT, create_hello, 300, 200, false, false},`

## VScript in short

```
# comment
window "Hello", 260, 160          # script window (width, height)
clicks = 0
func onClick(x, y)                # called when the window is clicked
  clicks = clicks + 1
  disc x, y, 4, cyan
  fill 20, 46, 200, 26, black
  text 20, 50, "Clicks: " + str(clicks), white
end
func reset()
  clicks = 0
end
button "Reset", 20, 100, 90, 32, reset
timer 100, reset                  # every 100 ms (optional)
```

Commands: `print`, `window`, `cls`, `rect`, `fill`, `line`, `circle`, `disc`, `text`, `button`, `timer`, `stop`, `beep hz, ms [, volume]`, `sound "name"` (click, open, close, error, notify, bounce, brick, lose, win, shoot, explode, reveal, flag, boom, hit…). Blocks: `if / elif / else / end`, `while … end`, `for i = 1 to 10 [step 2] … end`, `func … return … end`. Functions: `rnd(n) int abs sqrt sin cos min max len str time()`. Colours: `black white red green blue yellow cyan magenta grey orange` or `rgb(r, g, b)`. A script stuck in a loop is stopped after a step limit; errors show the line number.

## Licenses

RetroDesk code: MIT. JPEGDEC and PNGdec decoders (Larry Bank): Apache-2.0, zlib: zlib license. Helix MP3 decoder: RealNetworks Public Source License / Community Source License (see `src/third_party/helix_mp3`). Inter, VT323 and Silkscreen fonts: SIL Open Font License 1.1. The name and idea are inspired by V OS from volosprojects.net – RetroDesk is a separate implementation written from scratch.
