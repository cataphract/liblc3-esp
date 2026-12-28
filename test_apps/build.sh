#!/bin/sh
# Builds the test apps (never flashes them) with the warnings of the library as errors, and checks
#   * in the symbol tables, that the code and tables of every frame are in internal RAM or in flash as the options say: the
#     regression test for the linker*.lf.in files;
#   * that the library's code in internal RAM or static RAM is not more than 2 %, and its flash not more than 5 %, above
#     sizes_baseline_idf<version>.json.
# The builds: c6_encode (encoder only) for the ESP32-C6, default and without CONFIG_LC3_ENCODER_LTPF; c6_decode (with the
# reference paths) for the ESP32-C6, default and with the decoder in internal RAM; bench for the ESP32-H2, default and with
# all per-frame code in internal RAM, and for the ESP32-S3.
#   sh test_apps/build.sh [--update]      --update writes the measured sizes to the baseline
# Needs an ESP-IDF 5.5.6 or 6.1.1 environment (export.sh sourced), the versions that have a baseline. BUILD_DIR: the
# directory for the builds, default test_apps/build.
set -e
export LC3_WERROR=1
HERE=$(cd "$(dirname "$0")" && pwd)
OUT="${BUILD_DIR:-$HERE/build}"

# build DIR APP CHIP [NAME]: APP for CHIP in $OUT/DIR, with its sdkconfig.NAME over sdkconfig.defaults. The sdkconfig is in the
# build directory and made anew, so that these files always apply
build() {
    app="$HERE/$2"; dir="$OUT/$1"
    set -- "$3" -C "$app" -B "$dir" -D SDKCONFIG="$dir/sdkconfig" \
        -D SDKCONFIG_DEFAULTS="$app/sdkconfig.defaults${4:+;$app/sdkconfig.$4}"
    chip=$1; shift
    rm -f "$dir/sdkconfig"
    idf.py "$@" set-target "$chip"
    idf.py "$@" build
}

fail=0
RAM_RISCV='^408[0-7]' FLASH_RISCV='^42'     # addresses on the ESP32-C6 and ESP32-H2
RAM_S3='^403[7-9a-d]'
# placed WHERE NM ELF SYMBOL..: each symbol has a copy at an address that matches WHERE. Some names exist twice (fft is also a
# function of the float MDCT, which stays in flash)
placed() {
    where=$1 nm=$2 elf="$OUT/$3"; shift 3
    for sym; do
        addr=$("$nm" "$elf" | awk -v s="$sym" -v re="$where" '$3 == s && $1 ~ re {print $1; exit}')
        if [ -n "$addr" ]; then
            echo "placement ok: $sym at $addr in $(basename "$elf")"
        else
            echo "PLACEMENT WRONG: no $sym at $where in $elf"; fail=1
        fi
    done
}

build c6_encode c6_encode esp32c6
build c6_encode-noltpf c6_encode esp32c6 noltpf
build c6_decode c6_decode esp32c6
build c6_decode-iram c6_decode esp32c6 iram
build bench-h2 bench esp32h2
build bench-h2-iram bench esp32h2 iram
build bench-s3 bench esp32s3

NM=riscv32-esp-elf-nm
placed "$RAM_RISCV" $NM c6_encode/c6_encode.elf \
    lc3_encode fft lc3_mdct_forward_fx_q4 lc3_spec_encode_fx lc3_spectrum_lows_fx lc3_tns_analyze_fx
DECODER="lc3_spec_decode_fx lc3_mdct_inverse_fx lc3_ltpf_synthesize_fx"
placed "$FLASH_RISCV" $NM c6_decode/c6_decode.elf $DECODER
placed "$RAM_RISCV" $NM c6_decode-iram/c6_decode.elf $DECODER
LTPF="lc3_ltpf_analyse_fx correlate_fx detect_pitch_fx"
placed "$FLASH_RISCV" $NM bench-h2/bench.elf $LTPF
placed "$RAM_RISCV" $NM bench-h2-iram/bench.elf $LTPF
placed "$RAM_S3" xtensa-esp32s3-elf-nm bench-s3/bench.elf \
    lc3_xt_fft5 lc3_xt_quantize_nbits lc3_xt_dct16 lc3_xt_attdet_energy lc3_xt_tns_autocorr lc3_xt_lattice_4 lc3_xt_correlate
[ $fail -eq 0 ]

python "$HERE/sizes.py" c6_encode="$OUT/c6_encode/c6_encode.map" c6_encode_noltpf="$OUT/c6_encode-noltpf/c6_encode.map" \
    bench_h2="$OUT/bench-h2/bench.map" bench_h2_iram="$OUT/bench-h2-iram/bench.map" bench_s3="$OUT/bench-s3/bench.map" \
    > "$OUT/sizes.json"
python "$HERE/../test/bench_check.py" "$HERE/sizes_baseline_idf$ESP_IDF_VERSION.json" "$OUT/sizes.json" "$@"
echo "RESULT: PASS"
