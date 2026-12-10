# Calibrating "near"

The small door (ESP32-C3) and the XL (ESP32-S3) on a shelf, both on one access point (channel 9), power saving on,
the person who moved them stepping out of the line between them. `trace.txt` holds every radio sample both doors
heard (`t_ms from to rssi txq flags seq`; A is the XL, B the small door), cut into segments by `# ...` lines.
`radiotest replay trace.txt [in out]` plays it through the engine; `radiotest checks` does that with the shipped
thresholds (`radio_cal`). The trace was recorded with `tools/friends_log.py --cal` (segments marked with `--mark`).

| distance | small door hears the XL | the XL hears the small door | pair (path gain, both ways) |
|---|---|---|---|
| 30 cm | -36 dBm | -53 dBm | -65 dB |
| 50 cm | -51 | -65 | -78 |
| 100 cm | -61 | -73 | -87 |
| 200 cm | -62 | -75 | -88 |
| 50 cm again | -46 | -60 | -73 |

So: near at -80 or stronger, far again at -85 or weaker (the 75th percentile, for 6 s). The XL hears 14 to 17 dB
less than the small door at every distance; averaging both directions takes care of that. Beyond a metre the signal
hardly changes, so "near" means within about half a metre.

Notes on the segments: the first placement was about 30 cm (labelled so). The doors were moved twice before the next
marker was added (at about 550 s to 100 cm, at about 1410 s back to 50 cm): those stretches are labelled `moving` or
left in `at 200`. With other pairs (two small doors, two XLs) the values will differ.
