# How the firmware is organised

`src/main.cpp` holds Wi-Fi, the setup page, the door's web page, the clock, serial commands and updates. Everything
else is in headers here. The parts marked *pure* have no chip code, so the PC simulator and tests run them as they are.

| | |
|---|---|
| `draw.h` | pictures and drawing: the room, sprites, things seen through the window |
| `world.h` | lights, day and night, places, furniture he hides behind, small moving extras |
| `script.h` | the steps scripts are made of, his activities, the elf, the cat, things |
| `house.h` | the house that runs it all: choosing what he does next, the camera, loading packs |
| `show.h` | what the porthole shows: the house, the faces at the glass, the front door, both sides of a visit |
| `sweep.h`, `doorgeom.h` | the front door swinging open for a visit (`doorgeom.h` is made by `tools/doorview.py`) |
| `greet.h` | hello and goodbye when a friend's door comes near or goes |
| `pack.h` | the pack format: reading and checking packs |
| `look.h`, `name.h` | his name and colours |
| `radio.h` | the radio link: what a door says, who is near (pure) |
| `radio_esp.h` | the radio link on the chip: ESP-NOW, the home Wi-Fi, timers |
| `visit.h`, `visitglue.h` | visits between doors: who goes where and when (pure), and its join to the house |
| `assets.h` | names and sizes of the art (the pictures are in `packs/pack0.bin`; both made by `tools/mkassets.py` from `art/`) |
| `gc9d01.h`, `lcd_xl.h` | the two round screens |
| `st7789_147.h` | a third, rectangular screen: the Waveshare ESP32-C3-LCD-1.47 bare board, for trying the firmware without a door |
| `lcd_c3.h` | the small build runs on both ESP32-C3 boards: at start it asks which one it is on and uses that screen |
| `touch_xl.h` | the XL's touch screen (a tap calls him to the porthole) |
| `webpage.h`, `ui.h` | the door's web pages and its own screens (start-up, set-up code) |
| `font.h`, `text.h` | the small fonts and text drawing for the door's own screens |

The design of visits is in [docs/VISITS.md](../docs/VISITS.md).
