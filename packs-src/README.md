# Packs: new art and activities

All the pictures live in **packs**, not in the firmware. Pack 0 (`packs/pack0.bin`) is the house as it ships. More
packs can add to it: new things for the elf to do, new animations, things that appear (Santa, a sleigh, fireworks
outside the window), each with the dates and hours it belongs to. A pack can also replace any of the house's
pictures by name.

A pack is a folder with a `pack.json` and its pictures; `newyear/` here is a complete example (fireworks outside the
window on New Year's Eve). Build it, then watch it in the simulator (see [tools/](../tools/README.md)) before a door
ever sees it:

```sh
python3 tools/mkpack.py packs-src/newyear              # -> packs/newyear.bin
PEEKER_PACKS=packs/newyear.bin:packs/pack0.bin ./elfsim 40 30 7 359 1000 - 1020 | ffmpeg -f rawvideo -pix_fmt rgb24 -s 1280x640 -r 30 -i - -pix_fmt yuv420p newyear.mp4
```

(359 days to Christmas is 31 December; minute 1020 is 5 pm.) The format of `pack.json` and the script steps are
described at the top of `tools/mkpack.py`.

To send a pack to a door over Wi-Fi (doors you built yourself, with your update password):
`tools/pushpack.sh peeker-xl.local packs/newyear.bin`. The door writes it after the house, checks it and restarts.
Or build a full image with it for USB: `EXTRA_PACKS=packs/newyear.bin ./build.sh 2.0.1`. Either way the door's page
lists the pack's activities with the others.

Things to know:
- Every script is checked when the door starts. A pack with a mistake is left out (the serial port says why) and the
  door goes on without it.
- The small door has about 245 kB for packs after the house, the XL about 9 MB. `mkpack.py` warns when a pack is
  bigger than the small door's room.
- Pack scripts use zooms for the 160-pixel screen (WIDE, MID, NEAR, TIGHT); the XL scales them.
