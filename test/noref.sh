#!/bin/sh
# Host test of LC3_REFERENCE_PATHS: builds the library twice, with the reference paths (1) and without (0), and checks
#   - the fast encoder (lc3_fast_encode 1) and the fast decoder (lc3_fast_decode 1) give identical output in both builds
#   - without the reference paths every configuration only they serve is refused (setup returns NULL, lc3_encode()
#     returns -1 with lc3_fast_encode 0), with them every one is served
#   - configurations the fast paths do not serve are rejected in both builds (no fallback to the reference code)
#   - the other host test programs compile against the library without the reference paths (they need the
#     reference encoder or decoder to run, so they are not run: test/run.sh runs them with the paths)
# Needs gcc; run from anywhere:  sh test/noref.sh
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
L="$ROOT/liblc3"
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
FLAGS="-O2 -Wall -Wextra ${WERROR--Werror} -DLC3_PLUS=0 -DLC3_PLUS_HR=0"
SRCS=$(ls "$L"/src/*.c)

for ref in 1 0; do
    gcc $FLAGS -DLC3_REFERENCE_PATHS=$ref -I"$L/include" -I"$L/src" -I"$ROOT/include" "$HERE/noref_check.c" $SRCS -lm -o "$W/check$ref"
    "$W/check$ref" > "$W/out$ref.txt"
done
if grep -q FAIL "$W/out0.txt" "$W/out1.txt"; then
    cat "$W/out0.txt" "$W/out1.txt"; echo "LC3_REFERENCE_PATHS: FAILED"; exit 1
fi
h1=$(grep '^hash' "$W/out1.txt"); h0=$(grep '^hash' "$W/out0.txt")
if [ "$h1" != "$h0" ]; then
    echo "LC3_REFERENCE_PATHS: output differs (with $h1, without $h0)"; exit 1
fi
[ "$(grep -c ': refused' "$W/out0.txt")" = 5 ] && ! grep -q ': served' "$W/out0.txt" || {
    echo "LC3_REFERENCE_PATHS 0: a reference-only configuration was served:"; cat "$W/out0.txt"; exit 1; }
[ "$(grep -c ': served' "$W/out1.txt")" = 5 ] && ! grep -q ': refused' "$W/out1.txt" || {
    echo "LC3_REFERENCE_PATHS 1: a configuration was refused:"; cat "$W/out1.txt"; exit 1; }
for ref in 0 1; do
    [ "$(grep -c ': rejected$' "$W/out$ref.txt")" = 4 ] || {
        echo "LC3_REFERENCE_PATHS $ref: a configuration the fast paths do not serve was accepted:"; cat "$W/out$ref.txt"; exit 1; }
done
echo "LC3_REFERENCE_PATHS: fast encoder and decoder output identical with and without the reference paths ($h1);" \
     "5 reference-only configurations refused without them, served with them; 4 configurations the fast paths" \
     "do not serve rejected in both builds"

for t in mdct_accuracy quality encode_dump sns_accuracy decode_accuracy decode_dump; do
    gcc $FLAGS -DLC3_REFERENCE_PATHS=0 -I"$L/include" -I"$L/src" -I"$ROOT/include" "$HERE/$t.c" $SRCS -lm -o "$W/$t"
done
echo "LC3_REFERENCE_PATHS 0: the other host test programs compile"
