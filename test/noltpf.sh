#!/bin/sh
# Host test of LC3_ENCODER_LTPF: builds the fast encoder with the LTPF analysis (1) and without (0), and checks
#   - the bitstreams are identical at the bitrates where the LTPF of the decoder has a null gain (48 kHz from 110 B in
#     10 ms, 83 B in 7.5 ms), and differ at every other configuration
#   - without the analysis they do not depend on LC3_REFERENCE_PATHS, which changes the layout of the encoder state
#   - the encoder state is smaller without it
#   - every frame decodes
# Needs gcc; run from anywhere:  sh test/noltpf.sh
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
for v in 1:0 0:0 0:1; do
    gcc -O2 -Wall -Wextra ${WERROR--Werror} -DLC3_PLUS=0 -DLC3_PLUS_HR=0 -DLC3_ENCODER_LTPF=${v%:*} -DLC3_REFERENCE_PATHS=${v#*:} \
        -I"$ROOT/liblc3/include" -I"$ROOT/liblc3/src" "$HERE/noltpf_check.c" "$ROOT"/liblc3/src/*.c -lm -o "$W/check"
    "$W/check" > "$W/$v" || { echo "LC3_ENCODER_LTPF:LC3_REFERENCE_PATHS $v: a frame or a setup failed"; exit 1; }
done
sed 's/ state .*//' "$W/0:0" > "$W/a"
sed 's/ state .*//' "$W/0:1" > "$W/b"
cmp -s "$W/a" "$W/b" || { echo "LC3_ENCODER_LTPF 0: the output depends on LC3_REFERENCE_PATHS"; exit 1; }
paste -d ' ' "$W/1:0" "$W/0:0" | awk '
    { null = $3 == 48000 && $8 >= ($1 == 10000 ? 110 : 83)
      if (($10 == $22) != null) { print "LC3_ENCODER_LTPF: unexpected " ($10 == $22 ? "identical" : "different") " output: " $0; bad = 1 }
      if ($24 >= $12) { print "LC3_ENCODER_LTPF 0: the encoder state is not smaller: " $0; bad = 1 }
      n[null]++ }
    END { if (bad || n[1] != 4 || n[0] != 14) exit 1 }' || { echo "LC3_ENCODER_LTPF: FAILED"; exit 1; }
echo "LC3_ENCODER_LTPF: output identical with and without the analysis at 4 configurations with a null LTPF gain," \
     "different at 14 others; smaller state without it"
