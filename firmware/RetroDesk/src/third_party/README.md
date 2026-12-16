Bundled third-party decoders (Apache License 2.0, see LICENSE in each folder):

- jpegdec/ – JPEGDEC 1.8.5 by Larry Bank (https://github.com/bitbank2/JPEGDEC)
- pngdec/  – PNGdec 1.1.7 by Larry Bank (https://github.com/bitbank2/PNGdec), includes zlib (zlib license)

RetroDesk changes: .inl files renamed to _inl.h (the Arduino IDE does not copy .inl files), SIMD assembler paths switched off (plain C on every chip),
PNG_MAX_BUFFERED_PIXELS raised so PNG images up to 1024 px wide can be shown.
