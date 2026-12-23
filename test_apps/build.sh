#!/bin/sh
# Builds test_apps/c6_encode (default options: fast encoder only, its code in internal RAM except LTPF) and
# test_apps/c6_decode (with the reference paths, as its sdkconfig.defaults says; default and with
# CONFIG_LC3_DECODER_HOT_IN_IRAM) for the ESP32-C6 (never flashes them) and checks in the symbol table that the
# per-frame encoder code and tables are in internal RAM (0x4080xxxx to 0x4087xxxx), and the LTPF analysis and the
# per-frame fast decoder code only with their options: the regression test for the linker*.lf.in files.
# Then builds test_apps/h2_bench for the ESP32-H2 (default and with all per-frame code in internal RAM) and fails if the
# library's code in internal RAM or static RAM is more than 2 %, or its flash more than 5 %, above
# sizes_baseline_idf<version>.json, in these builds, in c6_encode (default and without CONFIG_LC3_ENCODER_LTPF) or in
# test_apps/xtensa_simd, which it builds for the ESP32-S3 with CONFIG_LC3_XTENSA_SIMD. "--update" writes the measured sizes to
# that file. Needs an ESP-IDF 5.5.6 or 6.1.1 environment (export.sh sourced), the versions that have a baseline. Run from
# anywhere:  sh test_apps/build.sh
set -e
export LC3_WERROR=1   # warnings of the library and of the test apps are errors
HERE=$(cd "$(dirname "$0")" && pwd)
APP="$HERE/c6_encode"
BUILD="${BUILD_DIR:-$APP/build}"
rm -f "$BUILD/sdkconfig"   # the sdkconfig lives in the build directory: sdkconfig.defaults always applies
idf.py -C "$APP" -B "$BUILD" -D SDKCONFIG="$BUILD/sdkconfig" set-target esp32c6
idf.py -C "$APP" -B "$BUILD" -D SDKCONFIG="$BUILD/sdkconfig" build
ELF="$BUILD/c6_encode.elf"
NBUILD="$BUILD-noltpf"   # the same without CONFIG_LC3_ENCODER_LTPF, for its sizes
rm -f "$NBUILD/sdkconfig"
idf.py -C "$APP" -B "$NBUILD" -D SDKCONFIG="$NBUILD/sdkconfig" \
    -D SDKCONFIG_DEFAULTS="$APP/sdkconfig.defaults;$APP/sdkconfig.noltpf" set-target esp32c6
idf.py -C "$APP" -B "$NBUILD" -D SDKCONFIG="$NBUILD/sdkconfig" \
    -D SDKCONFIG_DEFAULTS="$APP/sdkconfig.defaults;$APP/sdkconfig.noltpf" build
fail=0
# some names exist twice (fft is also a function of the float MDCT, which stays in flash): any copy in RAM counts
for sym in lc3_encode fft lc3_mdct_forward_fx_q4 lc3_spec_encode_fx lc3_spectrum_lows_fx lc3_tns_analyze_fx; do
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

HAPP="$HERE/h2_bench"
HBUILD="${BUILD_DIR:+$BUILD_DIR/h2_bench}"
HBUILD="${HBUILD:-$HAPP/build}"
rm -f "$HBUILD/sdkconfig" "$HBUILD-iram/sdkconfig"
idf.py -C "$HAPP" -B "$HBUILD" -D SDKCONFIG="$HBUILD/sdkconfig" set-target esp32h2
idf.py -C "$HAPP" -B "$HBUILD" -D SDKCONFIG="$HBUILD/sdkconfig" build
idf.py -C "$HAPP" -B "$HBUILD-iram" -D SDKCONFIG="$HBUILD-iram/sdkconfig" \
    -D SDKCONFIG_DEFAULTS="$HAPP/sdkconfig.defaults;$HAPP/sdkconfig.iram" set-target esp32h2
idf.py -C "$HAPP" -B "$HBUILD-iram" -D SDKCONFIG="$HBUILD-iram/sdkconfig" \
    -D SDKCONFIG_DEFAULTS="$HAPP/sdkconfig.defaults;$HAPP/sdkconfig.iram" build
for sym in lc3_ltpf_analyse_fx correlate_fx detect_pitch_fx; do
    flash=$(riscv32-esp-elf-nm "$HBUILD/h2_bench.elf" | awk -v s="$sym" '$3 == s && $1 ~ /^42/ {print $1; exit}')
    iram=$(riscv32-esp-elf-nm "$HBUILD-iram/h2_bench.elf" | awk -v s="$sym" '$3 == s && $1 ~ /^408[0-7]/ {print $1; exit}')
    if [ -n "$flash" ] && [ -n "$iram" ]; then
        echo "LTPF placement ok: $sym in flash at $flash by default, in IRAM at $iram with the option"
    else
        echo "LTPF PLACEMENT WRONG: $sym (default: ${flash:-not in flash}, option: ${iram:-not in IRAM})"; fail=1
    fi
done
[ $fail -eq 0 ] || exit 1
SAPP="$HERE/xtensa_simd"
SBUILD="${BUILD_DIR:+$BUILD_DIR/xtensa_simd}"
SBUILD="${SBUILD:-$SAPP/build}"
rm -f "$SBUILD/sdkconfig"
idf.py -C "$SAPP" -B "$SBUILD" -D SDKCONFIG="$SBUILD/sdkconfig" set-target esp32s3
idf.py -C "$SAPP" -B "$SBUILD" -D SDKCONFIG="$SBUILD/sdkconfig" build
for sym in lc3_xt_fft5 lc3_xt_quantize_nbits lc3_xt_correlate lc3_xt_dct16; do
    iram=$(xtensa-esp32s3-elf-nm "$SBUILD/xtensa_simd.elf" | awk -v s="$sym" '$3 == s && $1 ~ /^403[7-9a-f]/ {print $1; exit}')
    if [ -n "$iram" ]; then
        echo "Xtensa placement ok: $sym in IRAM at $iram"
    else
        echo "XTENSA PLACEMENT WRONG: $sym not in IRAM"; fail=1
    fi
done
[ $fail -eq 0 ] || exit 1
python "$HERE/sizes.py" c6_encode="$BUILD/c6_encode.map" \
    c6_encode_noltpf="$NBUILD/c6_encode.map" h2_bench="$HBUILD/h2_bench.map" \
    h2_bench_iram="$HBUILD-iram/h2_bench.map" \
    xtensa_simd="$SBUILD/xtensa_simd.map" > "$BUILD/sizes.json"
python "$HERE/../test/bench_check.py" "$HERE/sizes_baseline_idf$ESP_IDF_VERSION.json" "$BUILD/sizes.json" "$@"
echo "RESULT: PASS"
