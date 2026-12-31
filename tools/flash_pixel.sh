#!/bin/sh
# Compile the pixel clock's firmware (Ulanzi TC001) and write it over USB.
#
#   sugarsense-display/tools/flash_pixel.sh              compile + flash
#   sugarsense-display/tools/flash_pixel.sh --erase      the same, and forget its Wi-Fi and pairing (a first flash)
#   sugarsense-display/tools/flash_pixel.sh --compile    compile only
#
# The same tools as tools/flash.sh. Some of these clocks carry 4 MB of flash
# and some 8: the build is laid out for 4 and runs on both.
# BEFORE YOUR FIRST FLASH read the clock's own firmware out, so you can go back:
#   esptool --chip esp32 --port PORT --baud 115200 read-flash 0 ALL factory.bin
#   esptool --chip esp32 --port PORT --baud 115200 write-flash 0 factory.bin   (the way back)
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
SKETCH="$HERE/../firmware/sugarsense_pixel"
BUILD="${SS_PIXEL_BUILD:-${TMPDIR:-/tmp}/sugarsense-pixel-build}"
FQBN='esp32:esp32:esp32:CPUFreq=240,FlashMode=dio,FlashFreq=40,FlashSize=4M,PartitionScheme=min_spiffs'

mkdir -p "$BUILD"
# Map your home folder out of the firmware file (see flash.sh).
MAP="-ffile-prefix-map=/$HOME=. -ffile-prefix-map=$HOME=."
arduino-cli compile --warnings default --fqbn "$FQBN" --build-path "$BUILD" --library "$HERE/../firmware/SugarSenseShared" \
  --build-property "compiler.c.extra_flags=$MAP" \
  --build-property "compiler.cpp.extra_flags=$MAP" \
  --build-property "compiler.S.extra_flags=$MAP" \
  "$SKETCH"
[ "$1" = "--compile" ] && exit 0

PORT="${SS_PIXEL_PORT:-$(ls /dev/cu.usbserial* /dev/cu.wchusbserial* 2>/dev/null | head -1)}"
[ -n "$PORT" ] || { echo "no USB serial port: is the clock plugged in and switched on?"; exit 1; }
# 115200: this clock's USB chip lost bytes at 460800.
#
# Entering the download mode sometimes catches the pin that chooses the flash
# chip's voltage (GPIO12) at the wrong level: the chip then gets 1.8 V instead
# of 3.3 and does not answer. It is harmless and a matter of trying again, so:
# ask who is there first, and write in the same session that got an answer.
ESP="esptool --chip esp32 --port $PORT --baud 115200"
for try in 1 2 3 4 5 6 7 8 9 10; do
  if $ESP --after no-reset flash-id 2>&1 | grep -q "Detected flash size: [48]MB"; then ready=1; break; fi
  echo "the flash chip did not answer, trying again ($try)"
done
[ -n "$ready" ] || { echo "the flash chip never answered: unplug the clock, switch it off and on, and try again"; exit 1; }
[ "$1" = "--erase" ] && ERASE=--erase-all
$ESP --before no-reset --after no-reset write-flash $ERASE \
  0x1000 "$BUILD/sugarsense_pixel.ino.bootloader.bin" \
  0x8000 "$BUILD/sugarsense_pixel.ino.partitions.bin" \
  0xe000 "$BUILD/boot_app0.bin" \
  0x10000 "$BUILD/sugarsense_pixel.ino.bin"
# Restarted by a session of its own: at the end of the one above the "download"
# pin is still held, and the clock would sit there dark until its next restart.
$ESP flash-id >/dev/null 2>&1 || true
