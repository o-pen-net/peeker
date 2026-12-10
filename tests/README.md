# Tests

`tools/regress.sh` builds the simulator for both screens, plays fixed scenes (a day, bedtime, every activity, each
hiding place, the New Year pack) and compares every picture with `fingerprints.txt`; it also checks that damaged
packs are refused. For visits it plays the front door swinging open, leaving and coming home, hosting a friend and
what the two do together, checks their timing with `visit_timeline.py`, and runs the new house on the firmware from
before visits. It also runs the programs here:

| | |
|---|---|
| `radio_test.cpp` | virtual doors in one program (doors carried closer and apart, lost hellos, roaming, restarts, crowds of strangers, forged and damaged frames), and a fuzz test under the address sanitizer |
| `visit_test.cpp`, `vair.h` | visits between two to four doors over the same virtual air, with a ledger checked on every frame (an elf is never on two doors, never lost), and random storms of faults |
| `host_ready.cpp`, `visit_fuzz.cpp` | one house's side of a visit: how fast a host is ready; orders in any order |
| `visit_timeline.py` | visit timing from the simulator's log |
| `radio/` | the golden hellos (`hello_v1.hex`, `hello_visit.hex`) and a measured radio trace for calibrating "near" |
| `bench/sweep_float.h` | the door swing with floats per pixel, for timing on the boards only |
| `doorgeom.txt`, `fingerprints.txt` | expected results |

Each program has its build line at the top of its file; for example
`g++ -O2 -std=c++17 -Iinclude tests/radio_test.cpp -o radiotest && ./radiotest checks`.

`regress.sh` needs g++, zlib and python3. Two older states it compares with are kept as files in `tests/old/`:
`pack0-1.9.0.bin` (the house as released in 1.9.0) and `pre-visits.tar.gz` (the simulator's sources and the house
from just before visits). It takes about three minutes. It builds everything with `-ffp-contract=off`, so the pictures
are the same on every machine. GitHub runs it on every push to main, before building the firmware. If you change how
he looks on purpose, look at the result in the simulator, then `tools/regress.sh --update` and commit the new
fingerprints.
