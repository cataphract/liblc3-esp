#!/bin/sh
# Runs the LC3 conformance test software of the Bluetooth SIG on the fast encoder and decoder. Needs docker and your own
# copy of that software (LC3 Conformance Interoperability Test Software, a zip file): its licence does not allow
# distributing it, so it is not here and this script does not download it. See test/conformance/README.md.
#
#   sh test/conformance/run.sh [-w WORK] [-j JOBS] [-c CFLAGS] ZIP [PATTERN ...]
#
# PATTERN: run only the tests whose name contains it, such as ENC, EDC, DEC, NB or LC3.ENC.FB.BV-01-C.
# WORK: directory for downloads, builds and reports (default ~/.cache/liblc3-esp-conformance). JOBS: tests in parallel
# (default half of the processors). CFLAGS: added to the build of the codec, such as -DLC3_ENCODER_LTPF=0.
# Exit status is non-zero if a test fails or does not complete.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
IMAGE=${IMAGE:-liblc3-esp-conformance}
WORK=${XDG_CACHE_HOME:-$HOME/.cache}/liblc3-esp-conformance
JOBS=0
CFLAGS=
while getopts w:j:c: o; do
    case $o in
    w) WORK=$OPTARG ;;
    j) JOBS=$OPTARG ;;
    c) CFLAGS=$OPTARG ;;
    *) exit 2 ;;
    esac
done
shift $((OPTIND - 1))
if [ ! -f "$1" ]; then
    echo "usage: sh test/conformance/run.sh [-w WORK] [-j JOBS] [-c CFLAGS] ZIP [PATTERN ...]" >&2
    echo "ZIP: your copy of the LC3 conformance test software (test/conformance/README.md)" >&2
    exit 2
fi
ZIP=$(realpath "$1")
shift
docker image inspect "$IMAGE" > /dev/null 2>&1 || docker build -t "$IMAGE" "$HERE/docker"
mkdir -p "$WORK"
WORK=$(cd "$WORK" && pwd)
exec docker run --rm --init -u "$(id -u):$(id -g)" -e HOME=/tmp/home -v "$REPO":/repo:ro -v "$ZIP":/software.zip:ro \
    -v "$WORK":/work "$IMAGE" python3 -I /repo/test/conformance/run_tests.py --jobs "$JOBS" --cflags="$CFLAGS" -- "$@"
