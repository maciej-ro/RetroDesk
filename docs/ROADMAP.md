# RetroDesk – roadmap

Every step ends with a working version (builds for ESP32-C6 and ESP32-S3 + simulator screenshots).

| Step | Scope | Status |
|---|---|---|
| 1 | Project structure, ESP32-C6 2.16 (drawing in bands) and ESP32-S3 2.41 boards, canvas and fonts, window manager (windows, moving, minimizing, closing), desktop with icons, taskbar, Start menu with groups, context menu, Retro/Modern/Custom themes, BLE mouse (HID parser), touch, boot screen, Calculator, System, Settings, About | ✅ 0.1.0 |
| 2 | **Files** – SD card manager (list, file type icons, copy/cut/paste, rename, delete, opening files), dialogs, **on-screen keyboard**, text viewer, **Wi-Fi** (network list, password, remembered network, NTP time), new logo | ✅ 0.2.0 |
| 3 | **Web** (light text browser), **Text Edit**, **Startup**, **Screen Saver** (Starfield, Matrix, logo), **Paint**, **Sheet**, games **Minesweeper / Breakout / Star Shooter**, **VScript** | ✅ 0.3.0 |
| 4 | **Pictures** (JPEG/PNG/BMP, full screen, slide show), desktop and game **sounds** (ES8311), Web reset fix | ✅ 0.4.0 |
| 5 | **FlipTimer**, **Alarm Clock** with a sunrise, **Tuner** + metronome, **Noise Meter**, **Pixel the Pet**, **Marble**, **Level**; QMI8658 motion sensor and ES7210 microphone drivers | ✅ 0.5.0 |
| 6 | **Music** (MP3 from the card: folders, queue, shuffle / repeat, seeking, ID3 tags, level meters) and **Internet Radio** (MP3 streams, song titles, favourites, radio-browser.info directory); fixed-point Helix MP3 decoder, sample-rate switching in the ES8311 driver | ✅ 0.6.0 |
| 7 | **Recorder** (WAV / IMA ADPCM, VOX), **Wi-Fi Transfer** (files and firmware from the browser), **System Update** (OTA from the website), **StreamPad** (Bluetooth keyboard); C6 partition table with two program slots | ✅ 0.7.0 |
| 8 | More from the list: room thermometers (Xiaomi BLE sensors), Home Assistant panel, plane radar, radio alarm, sleep timer, recording the radio | |
| 8 | Fixes after hardware tests, desktop wallpaper from the SD card in the Custom theme, forms in the browser (search boxes) | |

Ideas for later: AAC radio streams, a MAX98357A speaker driver for the S3 board, resizable windows, BLE keyboard support, screenshots to the SD card, updates over Wi-Fi.
