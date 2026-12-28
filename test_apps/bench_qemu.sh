#!/bin/sh
# Builds test_apps/bench for the ESP32-S3 emulated by Espressif's QEMU, runs it there and judges it: see bench.py.
#   sh test_apps/bench_qemu.sh [--update]
# Needs the ESP-IDF environment, with qemu-xtensa (idf_tools.py install qemu-xtensa), and gcc. BUILD_DIR as in build.sh.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
APP="$HERE/bench"
DIR="${BUILD_DIR:-$HERE/build}/bench-qemu"
set -- "$DIR" "$@"
rm -f "$DIR/sdkconfig"
for step in "set-target esp32s3" build; do
    idf.py -C "$APP" -B "$DIR" -D SDKCONFIG="$DIR/sdkconfig" \
        -D SDKCONFIG_DEFAULTS="$APP/sdkconfig.defaults;$APP/sdkconfig.qemu" $step
done
python "$HERE/bench.py" qemu "$@"
