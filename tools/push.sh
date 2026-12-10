#!/bin/bash
# Send new firmware to the door over Wi-Fi.  tools/push.sh <address or peeker.local> [version]
# For the XL door: ENV=peeker_xl tools/push.sh peeker-xl.local 2.0.0
# This sends the firmware only. The house (packs/pack0.bin) is sent separately when it changed: tools/pushpack.sh.
set -e
cd "$(dirname "$0")/.."
HOST=${1:?address of the door, e.g. peeker.local or 192.168.1.50}; VER=${2:-dev}
ENV=${ENV:-peeker}; FILE="dist/${ENV}_${VER}_update.bin"
[ -f "$FILE" ] || { echo "no $FILE: build it first (ENV=$ENV ./build.sh $VER)"; exit 1; }
# 1.8 moved the art out of the firmware into its own part of the flash. A door on 1.7 or older has no room for it,
# and an update over Wi-Fi can't change that: such a door needs the full image over USB once.
NOW=$(curl -s ${IFACE:+--interface $IFACE} --max-time 10 "http://$HOST/info" | python3 -c "import json,sys; print(json.load(sys.stdin)['version'])" 2>/dev/null || true)
# (only a version that starts with numbers can be old: a build called dev or test is not 1.7)
NUM="import re,sys; m=re.match(r'(\d+)\.(\d+)', sys.argv[1]); v=[int(m.group(1)), int(m.group(2))] if m else None"
OLD=$(python3 -c "$NUM; print(1 if v and v < [1, 8] else 0)" "${NOW:-dev}")
NEW=$(python3 -c "$NUM; print(0 if v and v < [1, 8] else 1)" "$VER")
if [ -z "$NOW" ]; then echo "the door at $HOST doesn't answer (http://$HOST/info)"; exit 1; fi
if [ "$OLD" = 1 ] && [ "$NEW" = 1 ]; then
  echo "the door runs $NOW: $VER needs the full image over USB once (dist/${ENV}_${VER}_full.bin at 0x0), not an update over Wi-Fi"; exit 1; fi
ANS=$(curl -sS ${IFACE:+--interface $IFACE} --max-time 240 -H "X-Token: $(tr -d '\n' < secrets/ota_token)" -F "firmware=@$FILE" "http://$HOST/update"); echo "$ANS"
case "$ANS" in updated*) ;; *) echo "the door did not take the update"; exit 1;; esac
sleep 12; curl -sS ${IFACE:+--interface $IFACE} --max-time 10 "http://$HOST/info"; echo
echo "The firmware is in. If the house changed too, send it now: tools/pushpack.sh $HOST packs/pack0.bin 0"
