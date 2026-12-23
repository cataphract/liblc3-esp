#!/bin/sh
# Counts the RISC-V instructions of the fast encoder and decoder per frame, and their state, heap (tables, peak, stable use) and stack, on
# the recordings of test/bench_data, and fails if a figure is above baseline.json by more than its limit
# (test/bench_check.py). The code is built with the compiler and flags of the ESP32-C6 and runs in qemu-riscv32.
#   sh test/qemu/run.sh [--update]      --update writes the measured figures to baseline.json
# Needs an ESP-IDF 5.5.6 environment (riscv32-esp-elf-gcc in PATH), gcc, libglib2.0-dev and test/qemu/build_qemu.sh
# (QEMU_DIR: its PREFIX). WORK: the directory for builds and results.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
DATA="$ROOT/test/bench_data"
QEMU_DIR="${QEMU_DIR:-$HOME/.cache/liblc3-esp-qemu}"
if [ -z "$WORK" ]; then
    WORK=$(mktemp -d)
    trap 'rm -rf "$WORK"' EXIT
fi
rm -rf "$WORK/results"
mkdir -p "$WORK/results"
gcc -O2 -shared -fPIC -I"$QEMU_DIR" "$HERE/count.c" -o "$WORK/count.so" $(pkg-config --cflags --libs glib-2.0)
for m in enc enc_noltpf dec; do   # enc_noltpf: the encoder without CONFIG_LC3_ENCODER_LTPF
    case $m in
        enc) parts="-DLC3_ENCODER=1 -DLC3_DECODER=0";;
        enc_noltpf) parts="-DLC3_ENCODER=1 -DLC3_DECODER=0 -DLC3_ENCODER_LTPF=0";;
        dec) parts="-DLC3_ENCODER=0 -DLC3_DECODER=1";;
    esac
    riscv32-esp-elf-gcc -march=rv32imac_zicsr_zifencei -O2 -std=gnu17 -Wall -Wextra ${WERROR--Werror} -Wno-unused-parameter -Wno-deprecated-declarations -ffunction-sections -fdata-sections \
        -fstrict-volatile-bitfields -fno-jump-tables -fno-tree-switch-conversion \
        -DLC3_PLUS=0 -DLC3_PLUS_HR=0 -DLC3_REFERENCE_PATHS=0 $parts \
        -I"$ROOT/include" -I"$ROOT/liblc3/include" -I"$ROOT/liblc3/src" "$HERE/bench.c" "$ROOT"/liblc3/src/*.c \
        -nostartfiles -static -Wl,--gc-sections,--wrap=malloc,--wrap=calloc,--wrap=realloc -lm -o "$WORK/$m.elf"
done

# run NAME enc|enc_noltpf|dec FRAME_US RATE CHANNELS BYTES INPUT
run() {
    name=$1; m=$2; input=$7
    "$QEMU_DIR/qemu-riscv32" -plugin "$WORK/count.so,out=$WORK/results/$name.count" \
        "$WORK/$m.elf" "$3" "$4" "$5" "$6" "$DATA/$input" > "$WORK/results/$name.out" &
}
for m in enc enc_noltpf; do
    s=${m#enc}
    run enc48s_music$s     $m 10000 48000 2 120 music_48_2.s16
    run enc48s_speech$s    $m 10000 48000 2 120 speech_48_2.s16
    run enc48s_75_music$s  $m  7500 48000 2  90 music_48_2.s16
    run enc32m_music$s     $m 10000 32000 1  80 music_32_1.s16
    run enc24m_speech$s    $m 10000 24000 1  60 speech_24_1.s16
    run enc16m_speech$s    $m 10000 16000 1  40 speech_16_1.s16
    run enc16m_75_speech$s $m  7500 16000 1  30 speech_16_1.s16
    run enc8m_speech$s     $m 10000  8000 1  30 speech_8_1.s16
done
run dec48s_music     dec 10000 48000 2 120 d48s_music.lc3
run dec48s_speech    dec 10000 48000 2 100 d48s_speech.lc3
run dec48s_cast      dec 10000 48000 2 120 d48s_cast.lc3
run dec48s_75_music  dec  7500 48000 2  90 d48s_75_music.lc3
run dec32m_music     dec 10000 32000 1  80 d32m_music.lc3
run dec24m_speech    dec 10000 24000 1  60 d24m_speech.lc3
run dec16m_speech    dec 10000 16000 1  40 d16m_speech.lc3
run dec16m_75_speech dec  7500 16000 1  30 d16m_75_speech.lc3
run dec8m_speech     dec 10000  8000 1  30 d8m_speech.lc3
wait

python3 - "$WORK/results" > "$WORK/results.json" <<'P'
import glob, json, os, re, sys
res = {}
for count in sorted(glob.glob(sys.argv[1] + "/*.count")):
    name = os.path.basename(count)[:-6]
    c = re.match(r"frames (\d+) mean (\d+) worst (\d+)", open(count).read())
    o = re.match(r"hash (\w+) frames (\d+) state (\d+) tables (\d+) stack (\d+) peak (\d+) stable (\d+)",
                 open(count[:-6] + ".out").read())
    if not c or not o or c[1] != o[2] or c[1] == "0":
        sys.exit(f"{name}: the benchmark did not complete")
    res[name] = {"mean instructions": int(c[2]), "worst instructions": int(c[3]), "state": int(o[3]),
                 "tables": int(o[4]), "stack": int(o[5]), "heap peak": int(o[6]), "heap stable": int(o[7]), "hash": o[1]}
json.dump(res, sys.stdout, indent=1)
P
python3 "$ROOT/test/bench_check.py" "$HERE/baseline.json" "$WORK/results.json" "$@"
