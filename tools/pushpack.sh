#!/bin/bash
# Send a pack to a door over Wi-Fi:   tools/pushpack.sh <address> packs/<name>.bin [slot]
# Slot 1 is right after the house (the default); a pack in slot N replaces whatever was in slot N and after it.
# Slot 0 is the house itself (packs/pack0.bin, from 2.0 on): the door keeps it aside until it is whole and checked,
# then swaps it in; the packs after it stay if it takes the same number of 4 kB blocks as the old one. If it does
# not, they are gone: send each of them again afterwards (the last line printed lists the packs the door has).
# Uses the same password as firmware updates (secrets/ota_token). The door checks the pack and restarts with it.
# IFACE=wlan0 tools/pushpack.sh ... sends through that network connection (if the door is only reachable there).
set -e
cd "$(dirname "$0")/.."
HOST=${1:?address of the door, e.g. peeker-xl.local}; PACK=${2:?a pack file, e.g. packs/newyear.bin}; SLOT=${3:-1}
[ -f "$PACK" ] || { echo "no $PACK: build it with tools/mkpack.py"; exit 1; }
C="curl -sS ${IFACE:+--interface $IFACE}"
$C --max-time 120 -H "X-Token: $(tr -d '\n' < secrets/ota_token)" -F "pack=@$PACK" "http://$HOST/pack?slot=$SLOT"; echo
sleep 10; $C --max-time 10 "http://$HOST/info" | python3 -c "import json,sys; d=json.load(sys.stdin); print('packs:', d.get('packs'), '| left out:', d.get('left_out') or 'none')"
[ "$SLOT" = 0 ] && echo "A new house that changed size removes the packs after it: if one is missing above, send it again (tools/pushpack.sh $HOST packs/<name>.bin)."
exit 0
