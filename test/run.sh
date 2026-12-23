#!/bin/sh
# Host-side gate for the fast LC3 encoder and decoder (no board needed). Needs gcc and git; run from anywhere:
#   sh test/run.sh
#   1. the integer MDCT must match the float MDCT to >= 60 dB SNR (7.5 and 10 ms, 16 to 48 kHz)
#   2. the fast encoder (lc3_fast_encode 1) must stay within limits against the reference encoder, judged by decoding
#      both with the same decoder (SNR, segmental SNR, spectral distance; 16-bit PCM, 4 signals, 8 configs)
#   3. the integer SNS analysis must give the bitstream data of the float one on >= 97% of the frames, with band
#      gains within 2e-4 on those frames (7.5 and 10 ms)
#      test/tns_accuracy.c: the integer TNS analysis must give the data of the float one on >= 97% of the frames that
#      use a filter, and the filtered spectrum within 60 dB on those frames
#      test/noise_accuracy.c: the integer noise level must be the float one on >= 99.5% of random spectra
#      test/ltpf_accuracy.c: the integer LTPF analysis must take the decisions of the float one (pitch flag and
#      activation 99 %, pitch index within 1 on 98 % of the frames that are not quiet)
#   4. a negative control: a deliberately starved encoder must FAIL the gate (proves the gate can fail)
#   5. lc3_fast_encode 0 must be bit-exact with pristine upstream: the bitstreams of generated signals (7.5 and
#      10 ms), encoded by this tree and by the upstream commit UPSTREAM_BASE, must hash the same
#   6. the fast decoder (lc3_fast_decode 1) must stay within limits against the reference decoder on the same
#      bitstreams (SNR >= 70 dB, max deviation <= 16 LSB; 7.5/10 ms, 16-48 kHz, 5 % loss, random payloads)
#   7. decoding at lc3_fast_decode 0 must be bit-exact with pristine upstream (PCM hash, with lost frames)
#   8. test/noref.sh: LC3_REFERENCE_PATHS 0 gives the same fast output and refuses the reference-only configurations
#   9. test/noltpf.sh: LC3_ENCODER_LTPF 0 changes the output of the fast encoder only where the LTPF has an effect
#  10. liblc3/src/tables_fx.c is what test/gen_tables_fx.c makes from tables.c
# Exit status is non-zero on any failure.
UPSTREAM_BASE=96a3af0beb5487aca3b98a4b992a539a1f6d80d1   # the upstream release merged into liblc3/ (see CONTRIBUTING.md)

set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
L="$ROOT/liblc3"
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT

FLAGS="-O2 -Wall -Wextra ${WERROR--Werror} -DLC3_PLUS=0 -DLC3_PLUS_HR=0 -DLC3_REFERENCE_PATHS=1"   # the reference paths on: the fast paths are judged against them
SRCS=$(ls "$L"/src/*.c)

gcc $FLAGS -I"$L/include" -I"$L/src" "$HERE/mdct_accuracy.c" $SRCS -lm -o "$W/mdct_accuracy"
gcc $FLAGS -I"$L/include" -I"$L/src" "$HERE/quality.c" $SRCS -lm -o "$W/quality"
gcc $FLAGS -I"$L/include" -I"$L/src" "$HERE/encode_dump.c" $SRCS -lm -o "$W/dump_ours"
gcc $FLAGS -I"$L/include" -I"$L/src" "$HERE/sns_accuracy.c" $SRCS -lm -o "$W/sns_accuracy"
gcc $FLAGS -I"$L/include" -I"$L/src" "$HERE/tns_accuracy.c" $SRCS -lm -o "$W/tns_accuracy"
gcc $FLAGS -I"$L/include" -I"$L/src" "$HERE/noise_accuracy.c" $(echo "$SRCS" | tr ' ' '\n' | grep -v '/spec\.c$') -lm -o "$W/noise_accuracy"
gcc $FLAGS -I"$L/include" -I"$L/src" "$HERE/ltpf_accuracy.c" $SRCS -lm -o "$W/ltpf_accuracy"
gcc $FLAGS -I"$L/include" -I"$L/src" -I"$ROOT/include" "$HERE/decode_accuracy.c" $SRCS -lm -o "$W/decode_accuracy"
gcc $FLAGS -I"$L/include" -I"$L/src" "$HERE/decode_dump.c" $SRCS -lm -o "$W/ddump_ours"
gcc $FLAGS -I"$L/include" -I"$L/src" "$HERE/gen_tables_fx.c" "$L/src/tables.c" -lm -o "$W/gen_tables_fx"
"$W/gen_tables_fx" > "$W/tables_fx.c"
cmp "$W/tables_fx.c" "$L/src/tables_fx.c" || { echo "TABLES: tables_fx.c is not what gen_tables_fx.c prints"; exit 1; }
echo "TABLES: tables_fx.c matches tables.c"
"$W/mdct_accuracy"
"$W/sns_accuracy"
"$W/tns_accuracy"
"$W/noise_accuracy"
"$W/ltpf_accuracy"
"$W/quality"
if "$W/quality" --negative-control > "$W/neg.txt"; then
    echo "NEGATIVE CONTROL: the gate passed a deliberately degraded encoder - the gate is broken"; exit 1
fi
echo "NEGATIVE CONTROL: degraded encoder correctly rejected ($(grep 'QUALITY GATE' "$W/neg.txt"))"

mkdir "$W/up"
git -C "$ROOT" archive "$UPSTREAM_BASE" include src | tar -x -C "$W/up"
gcc $FLAGS -w -I"$W/up/include" -I"$W/up/src" "$HERE/encode_dump.c" $(ls "$W/up"/src/*.c) -lm -o "$W/dump_up"
ours=$("$W/dump_ours" 0)
up=$("$W/dump_up" 0)
if [ "$ours" != "$up" ]; then
    echo "ENCODER BIT-EXACTNESS: FAILED (ours $ours, upstream $up)"; exit 1
fi
echo "ENCODER BIT-EXACTNESS: lc3_fast_encode 0 identical to upstream $UPSTREAM_BASE (bitstream hash $ours)"
# the hash must also be sensitive: the fast encoder has to differ, or the check could not see a change
fast=$("$W/dump_ours" 1)
[ "$fast" != "$ours" ] || { echo "lc3_fast_encode 1 hash equals 0: the bit-exactness check is blind"; exit 1; }

"$W/decode_accuracy"
gcc $FLAGS -w -I"$W/up/include" -I"$W/up/src" "$HERE/decode_dump.c" $(ls "$W/up"/src/*.c) -lm -o "$W/ddump_up"
ours=$("$W/ddump_ours" 0)
up=$("$W/ddump_up")
if [ "$ours" != "$up" ]; then
    echo "DECODER BIT-EXACTNESS: FAILED (ours $ours, upstream $up)"; exit 1
fi
echo "DECODER BIT-EXACTNESS: lc3_fast_decode 0 identical to upstream $UPSTREAM_BASE (PCM hash $ours)"
fast=$("$W/ddump_ours" 1)
[ "$fast" != "$ours" ] || { echo "lc3_fast_decode 1 hash equals 0: the decoder bit-exactness check is blind"; exit 1; }
sh "$HERE/noref.sh"
sh "$HERE/noltpf.sh"
echo "ALL LC3 FAST CHECKS PASSED"
