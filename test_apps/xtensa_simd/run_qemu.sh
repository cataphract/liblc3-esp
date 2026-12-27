#!/bin/sh
# Builds the test app for the ESP32-S3, runs it in Espressif's QEMU, and fails unless every part passes and the codec hashes
# are those of the C code on this machine (host_codec.sh). Checks the output only: QEMU does not model the cycles, and
# the task that overwrites the vector registers is left out (main/Kconfig.projbuild).
#   sh test_apps/xtensa_simd/run_qemu.sh
# Needs an ESP-IDF environment with qemu-system-xtensa (idf_tools.py install qemu-xtensa) and gcc.
# BUILD_DIR: the directory for the build; TIMEOUT: seconds for the run, default 300.
set -e
APP=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
QEMU=
trap '[ -z "$QEMU" ] || kill "$QEMU" 2> /dev/null || true; rm -rf "$T"' EXIT
B="${BUILD_DIR:-$T/build}"
DEFAULTS="$APP/sdkconfig.defaults;$APP/sdkconfig.qemu"
rm -f "$B/sdkconfig"
idf.py -C "$APP" -B "$B" -D SDKCONFIG="$B/sdkconfig" -D SDKCONFIG_DEFAULTS="$DEFAULTS" set-target esp32s3
idf.py -C "$APP" -B "$B" -D SDKCONFIG="$B/sdkconfig" -D SDKCONFIG_DEFAULTS="$DEFAULTS" build
(cd "$B" && python -m esptool --chip esp32s3 merge_bin --fill-flash-size 4MB -o "$T/flash.bin" @flash_args)

: > "$T/out.txt"
qemu-system-xtensa -M esp32s3 -display none -monitor none -serial "file:$T/out.txt" \
    -drive "file=$T/flash.bin,if=mtd,format=raw" < /dev/null &
QEMU=$!
n=0
while ! grep -q 'BENCH END' "$T/out.txt" && [ $n -lt "${TIMEOUT:-300}" ] && kill -0 $QEMU 2> /dev/null; do
    sleep 1; n=$((n + 1))
done
tr -d '\r' < "$T/out.txt" | sed '/BENCH END/q' > "$T/run.txt"
grep -vE '^I \(' "$T/run.txt" || true

sh "$APP/host_codec.sh" > "$T/host.txt"
grep '^CODEC' "$T/run.txt" > "$T/codec.txt" || true
fail=0
diff "$T/host.txt" "$T/codec.txt" || { echo "the codec hashes differ from those of the C code (<)"; fail=1; }
grep -q '^XTENSA SIMD TESTS: PASS (5 parts ran)' "$T/run.txt" || { echo "the tests did not pass, or not all ran"; fail=1; }
[ $fail -eq 0 ] && echo "QEMU TESTS: PASS" || { echo "QEMU TESTS: FAIL"; exit 1; }
