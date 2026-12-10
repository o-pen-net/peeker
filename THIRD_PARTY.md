# Third-party notices

## Fonts in `include/font.h`

The status text on the screen (setup, Wi-Fi, address) uses two small bitmap fonts made by
`tools/mkfont.py` from:

- **DejaVu Sans Mono Bold** (the 12 × 20 font). DejaVu fonts are based on Bitstream Vera.
  Copyright (c) 2003 by Bitstream, Inc. All Rights Reserved. Bitstream Vera is a trademark of Bitstream, Inc.
  DejaVu changes are in the public domain. Licence: https://dejavu-fonts.github.io/License.html
- **GNU Unifont 16.0.04** (the 8 × 16 font). Copyright © 1998-2025 Roman Czyborra, Paul Hardy, Qianqian Fang,
  Andrew Miller, Johnnie Weaver, David Corbett, Nils Moskopp, Rebecca Bettencourt, Ho-Seok Ee, et al.
  Dual-licensed under the GNU GPL 2 or later with the GNU font embedding exception, or the SIL Open Font
  License 1.1; used here under the SIL Open Font License 1.1: https://openfontlicense.org
  Project page: https://unifoundry.com/unifont/

## Screen start-up sequences

- The GC9D01 register start-up sequence in `include/gc9d01.h` (small door) follows Waveshare's example code for
  the ESP32-C3-LCD-0.71.
- The ST7789 start-up sequence in `include/st7789_147.h` (bare 1.47 inch board) follows Waveshare's example code
  for the ESP32-C3-LCD-1.47 (github.com/waveshareteam/ESP32-C3-LCD-1.47).
- The XL door's screen (GC9A01, `include/lcd_xl.h`) is driven by **LovyanGFX** (https://github.com/lovyan03/LovyanGFX),
  which PlatformIO fetches at build time; it is not included in this repository. LovyanGFX is under the FreeBSD licence.

## QR codes in `lib/qrcodegen/`

The QR codes on the set-up screens are made by **QR Code generator library** (C version) by Project Nayuki,
https://www.nayuki.io/page/qr-code-generator-library, under the MIT licence (the notice is at the top of
`lib/qrcodegen/pkqr.c` and `pkqr.h`). Its functions are renamed from `qrcodegen_` to `pkqr_`, because the ESP32's
own libraries contain another copy under the original names.
