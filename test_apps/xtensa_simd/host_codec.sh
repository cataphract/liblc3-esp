#!/bin/sh
# Prints the hashes that test_codec.c must print on the board, computed by the C code on this machine.
set -e
cd "$(dirname "$0")/../.."
T=$(mktemp -d); trap 'rm -r "$T"' EXIT
gcc -O2 -Wall -Wextra ${WERROR--Werror} -DLC3_PLUS=0 -DLC3_PLUS_HR=0 -DLC3_REFERENCE_PATHS=0 -Iliblc3/include -Iliblc3/src \
    test_apps/xtensa_simd/main/test_codec.c liblc3/src/*.c -lm -o "$T/codec"
"$T/codec"
