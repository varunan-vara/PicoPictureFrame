# Third-party notices

The MIT license in [LICENSE](../LICENSE) covers the code written for this project. These
files come from elsewhere and keep their own terms.

## STMicroelectronics fonts

`PicoFirmware/src/display/font/font8.c`, `font16.c`, `font20.c`, `font24.c` and
`PicoFirmware/include/display/font/fonts.h`. Copyright (c) 2014 STMicroelectronics, BSD-style
terms. Keep the license text in each file's header.

`font20.c` and `font24.c` came from an open-source Arduino library. Only the AVR include and the
`PROGMEM` markers were removed. Library name and license: TODO, fill in from where they were
downloaded, and keep the license text in each file's header. A comment in `font20.c` says the glyphs
are bitmaps of Courier New, which is worth a line here once the library's own terms are known.

## Lua

`PicoFirmware/lib/lua/` is Lua 5.4.7 from lua.org (tarball checked against the published SHA-256),
MIT licence, Copyright (C) 1994-2024 Lua.org, PUC-Rio. The licence text is at the end of `lua.h`.
Removed: `lua.c`, `luac.c`, `linit.c` and the io, os, package and debug libraries. Changed: one line in
`luaconf.h`, `LUA_32BITS` is 1.

## FatFs

`PicoFirmware/lib/fatfs/` is FatFs R0.15 by ChaN (elm-chan.org/fsw/ff), ff15.zip, SHA-256
`e0d76654d877e6c74be5ea3c395808794d495169514e98cbf6046168b8f4f070` as downloaded. BSD-style licence
(1-clause for binary redistribution), `LICENSE.txt` is in the folder. Only `ffconf.h` is changed
(long file names on, code page 437, no clock). The sample `diskio.c` is not used: `src/storage/sd_spi.c`
is ours. The hash is not published by the author, so it records what was downloaded, not a verified value.

## Inter font

`PicoFirmware/src/display/font/inter16.c` and `inter24.c` are 1-bit bitmaps rendered from Inter
(Medium 18pt and SemiBold 24pt) by `scripts/font_to_c.py`. Copyright 2020 The Inter Project
Authors, SIL Open Font License 1.1. The licence text is in `PicoFirmware/src/display/font/OFL-Inter.txt`.
The OFL allows embedding in firmware provided the licence travels with it and the font is not
sold by itself.

## Adafruit GFX 5x7 font

`PicoFirmware/src/display/font/font5x7.c`, converted from
[glcdfont.c](https://github.com/adafruit/Adafruit-GFX-Library/blob/master/glcdfont.c).
Copyright (c) 2012 Adafruit Industries, BSD license. Keep the notice and the disclaimer
in source copies, and reproduce them in the documentation of binary distributions.

## Raspberry Pi Pico SDK

Downloaded by the build, not copied into this repo. BSD-3-Clause, Copyright Raspberry Pi Ltd.
