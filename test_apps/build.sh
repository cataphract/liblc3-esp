#!/bin/sh
# Builds test_apps/c6_encode (default options: fast encoder only, CONFIG_LC3_ENCODER_HOT_IN_IRAM=y) and
# test_apps/c6_decode (with the reference paths, as its sdkconfig.defaults says; default and with
# CONFIG_LC3_DECODER_HOT_IN_IRAM) for the ESP32-C6 (never flashes them) and checks in the symbol table that the
# per-frame encoder code and tables are in internal RAM (0x4080xxxx to 0x4087xxxx), and the per-frame fast decoder
# code only with its option: the regression test for linker.lf.in and linker_dec.lf.in.
# Needs an ESP-IDF 5.5.6 environment (idf.py in PATH, IDF_PATH set). Run from anywhere:  sh test_apps/build.sh
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
APP="$HERE/c6_encode"
BUILD="${BUILD_DIR:-$APP/build}"
rm -f "$BUILD/sdkconfig"   # the sdkconfig lives in the build directory: sdkconfig.defaults always applies
idf.py -C "$APP" -B "$BUILD" -D SDKCONFIG="$BUILD/sdkconfig" set-target esp32c6
idf.py -C "$APP" -B "$BUILD" -D SDKCONFIG="$BUILD/sdkconfig" build
ELF="$BUILD/c6_encode.elf"
fail=0
# some names exist twice (fft is also a function of the float MDCT, which stays in flash): any copy in RAM counts
for sym in lc3_encode fft lc3_mdct_forward_fx_q4 lc3_spec_encode_fx lc3_spectrum_models; do
    addr=$(riscv32-esp-elf-nm "$ELF" | awk -v s="$sym" '$3 == s && $1 ~ /^408[0-7]/ {print $1; exit}')
    if [ -n "$addr" ]; then
        echo "IRAM ok: $sym at $addr"
    else
        echo "NOT IN IRAM: $sym"; fail=1
    fi
done

DAPP="$HERE/c6_decode"
DBUILD="${BUILD_DIR:+$BUILD_DIR/c6_decode}"
DBUILD="${DBUILD:-$DAPP/build}"
rm -f "$DBUILD/sdkconfig"
idf.py -C "$DAPP" -B "$DBUILD" -D SDKCONFIG="$DBUILD/sdkconfig" set-target esp32c6
idf.py -C "$DAPP" -B "$DBUILD" -D SDKCONFIG="$DBUILD/sdkconfig" build
idf.py -C "$DAPP" -B "$DBUILD-iram" -D SDKCONFIG="$DBUILD-iram/sdkconfig" \
    -D SDKCONFIG_DEFAULTS="$DAPP/sdkconfig.defaults;$DAPP/sdkconfig.iram" set-target esp32c6
idf.py -C "$DAPP" -B "$DBUILD-iram" -D SDKCONFIG="$DBUILD-iram/sdkconfig" \
    -D SDKCONFIG_DEFAULTS="$DAPP/sdkconfig.defaults;$DAPP/sdkconfig.iram" build
for sym in lc3_spec_decode_fx lc3_mdct_inverse_fx lc3_ltpf_synthesize_fx; do
    flash=$(riscv32-esp-elf-nm "$DBUILD/c6_decode.elf" | awk -v s="$sym" '$3 == s && $1 ~ /^42/ {print $1; exit}')
    iram=$(riscv32-esp-elf-nm "$DBUILD-iram/c6_decode.elf" | awk -v s="$sym" '$3 == s && $1 ~ /^408[0-7]/ {print $1; exit}')
    if [ -n "$flash" ] && [ -n "$iram" ]; then
        echo "decoder placement ok: $sym in flash at $flash by default, in IRAM at $iram with the option"
    else
        echo "DECODER PLACEMENT WRONG: $sym (default: ${flash:-not in flash}, option: ${iram:-not in IRAM})"; fail=1
    fi
done
[ $fail -eq 0 ] || exit 1
echo "RESULT: PASS"
