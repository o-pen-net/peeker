# Peeker

Peeker is an elf door: a little 3D-printed Christmas door with a round screen behind its porthole. On the
screen a pixel-art elf lives in his house. He reads by the fire with his cat, cooks at mealtimes, draws, plays hide
and seek, goes to bed in the evening, and every few minutes he comes up to the porthole and pulls faces at you.

<p align="center">
  <img src="docs/porthole.gif" width="200" alt="At the porthole">
  <img src="docs/reading.gif" width="200" alt="Reading by the fire">
  <img src="docs/cooking.gif" width="200" alt="Cooking">
</p>
<p align="center">
  <img src="docs/counting.gif" width="200" alt="Counting to ten">
  <img src="docs/hide_in_chest.gif" width="200" alt="Hiding in the chest">
  <img src="docs/bedtime.gif" width="200" alt="The elf asleep beside his cat">
</p>

He gets the time over Wi-Fi, so he eats and goes to bed by your clock, and the calendar on his wall counts the
days to Christmas. When two doors are near each other, the elves wave hello and visit each other. Everything runs
on the screen's own chip; there's no app and no account.

## Which screen

| Door | Screen | Firmware file |
|---|---|---|
| Small, about 7 × 10 cm | Waveshare ESP32-C3-LCD-0.71 (160 × 160) | `peeker-small-<version>.bin` |
| XL, about 10 × 15 cm | Waveshare ESP32-S3-Touch-LCD-1.28 (240 × 240) | `peeker-xl-<version>.bin` |
| None: a bare board on your desk | Waveshare ESP32-C3-LCD-1.47 (172 × 320, the elf in the middle) | `peeker-small-<version>.bin` |

The small file runs on both ESP32-C3 boards: it finds out at start which screen it has.

## Printing the door

The print files for both doors and their bases are on [MakerWorld](https://makerworld.com/en/models/3638980-peeker).

## Installing

Open the **[web installer](https://o-pen.net/door/install/)** in Chrome or Edge, plug the screen in with a USB-C
data cable and click **Install Peeker**. It picks the right version for your screen.

Or by hand: download the file for your screen from the [latest release](../../releases/latest), open the
[Espressif web flasher](https://espressif.github.io/esptool-js/), click **Connect**, set the address to **0x0**,
choose the file and click **Program**. If it won't connect, hold BOOT, tap RESET, let go of BOOT and try again.

## First start

1. The screen shows **SETUP**. On your phone, join the Wi-Fi **Peeker** (small) or **PeekerXL** (XL) with the
   password shown on the screen.
2. The setup page opens by itself (or go to `http://192.168.4.1`). Pick your home Wi-Fi (2.4 GHz), type its
   password and choose your time zone.
3. He restarts, joins your Wi-Fi and moves in.

His own page is then at **http://peeker.local/** (small) or **http://peeker-xl.local/** (XL): set the elf's schedule, call him
to the porthole, start an activity, turn the picture, manage friends and visits.

## More

| | |
|---|---|
| [docs/](docs/README.md) | friends nearby, visits, serial commands and the door's web addresses |
| [tools/](tools/README.md) | building it yourself, updates over Wi-Fi, the PC simulator |
| [packs-src/](packs-src/README.md) | packs: new art and activities |
| [include/](include/README.md) | how the firmware is organised |
| [tests/](tests/README.md) | the tests |

## Licence

MIT for the code and the art, see [LICENSE](LICENSE). Fonts and the screen start-up code come from elsewhere,
see [THIRD_PARTY.md](THIRD_PARTY.md).
