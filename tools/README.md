# Building and tools

## Building it yourself

You need [PlatformIO](https://platformio.org/) (`pip install platformio`), Python 3 and bash. From the top folder:

```sh
./build.sh 2.0.1                       # small door (ESP32-C3)
ENV=peeker_xl ./build.sh 2.0.1        # XL door (ESP32-S3)
```

Each build writes `dist/<name>_<version>_full.bin` (flash it at 0x0) and `dist/<name>_<version>_update.bin` (for
updates over Wi-Fi). Every push is built by GitHub Actions, and a tag like `v2.0.1` makes a release with both files.

**Coming from 1.7 or older:** flash the full file over USB once. In 1.8 the art moved out of the firmware into its
own part of the flash, and an update over Wi-Fi can't make that room.

## Updates over Wi-Fi

Your own builds can be updated over Wi-Fi. The first build makes a random password in `secrets/ota_token` (keep it,
and don't commit it); only its hash goes into the firmware. Then:

```sh
tools/push.sh peeker.local 2.0.1                       # sends dist/peeker_2.0.1_update.bin
ENV=peeker_xl tools/push.sh peeker-xl.local 2.0.1     # the XL door
```

`push.sh` sends the firmware only. The house (his pictures and the room, `packs/pack0.bin`) lives in its own part of
the flash and is sent separately whenever it changed, after the firmware:

```sh
tools/pushpack.sh peeker.local packs/pack0.bin 0      # slot 0 is the house
tools/pushpack.sh peeker.local packs/newyear.bin      # then every extra pack again, if the house changed size
```

A door with new firmware but the old house keeps working: it just lacks what the new house adds. A new house of a
different size removes the packs after it, so send those again (the script lists what the door has).

The release files are built with `NO_OTA=1`: they have no password, so updates over Wi-Fi are off. To update a door
flashed from a release, flash the new release over USB.

## Run it on a PC

The same drawing code runs on a PC. You need g++, zlib and ffmpeg (Debian or Ubuntu:
`sudo apt install g++ zlib1g-dev ffmpeg`).

```sh
gcc -O2 -c lib/qrcodegen/pkqr.c -o pkqr.o
g++ -O2 -Iinclude -Ilib/qrcodegen tools/sim.cpp pkqr.o -lz -o elfsim     # add -DELF_XL for the 240 x 240 picture
./elfsim 60 30 7 | ffmpeg -f rawvideo -pix_fmt rgb24 -s 1280x640 -r 30 -i - -pix_fmt yuv420p elf.mp4
```

The arguments, in order. Leave any tail off to get the defaults.

1. seconds to record (30)
2. frames per second (30)
3. random seed (7)
4. days to Christmas
5. seconds between his visits to the porthole (240)
6. a fixed order of activities as hex digits, `-` lets him choose (0 calendar, 1 hot chocolate, 2 TV, 3 meal,
   4 tree, 5 wave, 6 window, 7 ball, 8 toy car, 9 sofa, a run about, b bed, c hide, d seek, e read, f draw)
7. minute of the day to start at (-1, clock unknown)
8. minutes of his day per second of video (1/60, real time)
9. view: `both` 1280 × 640 (default), `port` 640 × 640, `raw` (the screen's own pixels, 160 or 240)
10. where he hides in hide and seek: 0 chest, 1 armchair, 2 tree (random)

Give ffmpeg the `-s` size of the view you picked. `./elfsim ui` plays the door's own screens instead (the start-up
animation, the set-up code, the "All set!" code), as raw frames of the screen's size.

## The tools

| | |
|---|---|
| `push.sh`, `pushpack.sh` | send firmware or a pack to a door over Wi-Fi |
| `mkassets.py` | turns the pictures in `art/` into `packs/pack0.bin` and `include/assets.h` |
| `mkpack.py` | builds a pack from a folder in `packs-src/` (format described at its top) |
| `sim.cpp` | the PC simulator |
| `regress.sh` | the picture regression tests (see [tests/](../tests/README.md)) |
| `doorview.py` | makes `include/doorgeom.h`, the front door's geometry for visits |
| `friends_log.py` | measures the radio link between two doors from a computer on the same Wi-Fi |
