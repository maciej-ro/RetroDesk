Helix fixed-point MP3 decoder (RealNetworks), taken from https://github.com/pschatzmann/arduino-libhelix
(src/libhelix-mp3). Licensed under the RealNetworks Public Source License (RPSL.txt) /
RealNetworks Community Source License (RCSL.txt) – see LICENSE.txt.
Changes for RetroDesk: helix_memory.h uses malloc/free; CLZ on RISC-V uses __builtin_clz.
Fixed-point is important here: the ESP32-C6 has no floating-point unit.
