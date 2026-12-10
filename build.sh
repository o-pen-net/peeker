#!/bin/bash
# Build the Peeker firmware:   ./build.sh [version]
# Writes dist/peeker_<version>_full.bin (write it at address 0x0 over USB: firmware, partition table and the art in
# packs/pack0.bin) and dist/peeker_<version>_update.bin (the firmware alone, for tools/push.sh over Wi-Fi).
# Needs PlatformIO (pio) and python3.
# Optional: a file local.env next to this script can set PIO=... and PLATFORMIO_CORE_DIR=... for your machine.
set -e
cd "$(dirname "$0")"
VER=${1:-dev}
ENV=${ENV:-peeker}          # ENV=peeker_xl for the 1.28" board (ESP32-S3)
if [ "$ENV" = peeker_xl ]; then CHIP=esp32s3; NAME=peeker_xl; CSV=partitions/xl.csv; else CHIP=esp32c3; NAME=peeker; CSV=partitions/small.csv; fi
# firmware slot size, and where the art packs go, from the partition table
part() { awk -F, -v n="$1" -v c="$2" '$1 ~ "^"n"[ \t]*$" { gsub(/[ \t]/, "", $c); print $c }' $CSV; }
SLOT=$(( $(part app0 5) )); PACKS_AT=$(part packs 4); PACKS_SIZE=$(( $(part packs 5) ))
P0=$(stat -c %s packs/pack0.bin 2>/dev/null || stat -f %z packs/pack0.bin)
[ "$P0" -le "$PACKS_SIZE" ] || { echo "packs/pack0.bin ($P0 bytes) is bigger than the packs partition ($PACKS_SIZE)"; exit 1; }
# EXTRA_PACKS="packs/newyear.bin ..." also puts those packs in the full image, after pack 0, each on a 4 kB boundary
# (where the door looks for them). For trying packs on a door before they come over the air.
PACK_PARTS="$PACKS_AT packs/pack0.bin"; AT=$(( (P0 + 4095) / 4096 * 4096 ))
for X in $EXTRA_PACKS; do SZ=$(stat -c %s "$X" 2>/dev/null || stat -f %z "$X")
  [ $((AT + SZ)) -le "$PACKS_SIZE" ] || { echo "$X does not fit in the packs partition"; exit 1; }
  PACK_PARTS="$PACK_PARTS $(printf '0x%x' $((PACKS_AT + AT))) $X"; AT=$(( (AT + SZ + 4095) / 4096 * 4096 )); done
[ -f local.env ] && . ./local.env
PIO=${PIO:-pio}
CORE=${PLATFORMIO_CORE_DIR:-$HOME/.platformio}; export PLATFORMIO_CORE_DIR=$CORE
# The update token: only its SHA-256 goes into the firmware; the token itself stays in secrets/ (never commit it).
# NO_OTA=1 ./build.sh builds without one (no updates over Wi-Fi; for an image to share with others).
if [ -n "$NO_OTA" ]; then HASH=""
else
if [ ! -s secrets/ota_token ]; then
  mkdir -p secrets && python3 -c "import secrets; print(secrets.token_hex(24))" > secrets/ota_token && chmod 600 secrets/ota_token
  echo "made a new update token in secrets/ota_token (keep it; tools/push.sh needs it)"
fi
HASH=$(python3 -c "import hashlib; print(hashlib.sha256(open('secrets/ota_token').read().strip().encode()).hexdigest())")
fi
export ELF_FLAGS="-DFW_VERSION=\\\"$VER\\\" -DOTA_HASH=\\\"$HASH\\\" $EXTRA_FLAGS"      # EXTRA_FLAGS: e.g. -DPEEKER_BENCH (tests/bench)
$PIO run -e $ENV
B=.pio/build/$ENV; F=$CORE/packages/framework-arduinoespressif32; mkdir -p dist
ESPTOOL=$CORE/packages/tool-esptool/esptool; [ -x "$ESPTOOL" ] || ESPTOOL="python3 -m esptool"
$ESPTOOL --chip $CHIP merge-bin -o dist/${NAME}_${VER}_full.bin --flash-mode keep --flash-freq keep --flash-size keep \
  0x0 $B/bootloader.bin 0x8000 $B/partitions.bin 0xe000 $F/tools/partitions/boot_app0.bin 0x10000 $B/firmware.bin \
  $PACK_PARTS > /dev/null
cp $B/firmware.bin dist/${NAME}_${VER}_update.bin
# the token itself must never be inside the image, only its hash
if [ -s secrets/ota_token ]; then TOK=$(tr -d '\n' < secrets/ota_token)
  if grep -qa "$TOK" dist/${NAME}_${VER}_full.bin; then echo "TOKEN FOUND IN IMAGE: do not publish"; exit 1; fi; fi
U=$(stat -c %s dist/${NAME}_${VER}_update.bin 2>/dev/null || stat -f %z dist/${NAME}_${VER}_update.bin)
echo "dist/${NAME}_${VER}_full.bin and dist/${NAME}_${VER}_update.bin; firmware $U of $SLOT bytes, $((SLOT - U)) free; art packs $AT of $PACKS_SIZE bytes at $PACKS_AT${EXTRA_PACKS:+ (with $EXTRA_PACKS)}"
