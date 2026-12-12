#!/bin/sh
# Objective quality evaluation of the fast encoder and decoder against the reference ones, in one command. The only
# requirement is docker: everything else (gcc, ffmpeg, python, numpy, scipy, ViSQOL, GstPEAQ) is in the image.
#
#   sh test/perceptual/run.sh [-i IMAGE] [-w WORK] [CONFIG.json] [--octets N] [--frame-us N]
#
# IMAGE defaults to ghcr.io/cataphract/liblc3-esp-quality (or $IMAGE). If it is not present it is pulled, and if it
# cannot be pulled it is built from test/perceptual/docker/quality-tools (about an hour). It runs run_eval.py in the
# image with the repository mounted read-only and WORK (default ~/.cache/liblc3-esp-quality) as its work directory; see
# the docstring of run_eval.py for the arguments, the config (default: test/perceptual/config.json; paths in a CONFIG.json
# are paths inside the container, "tree" may name /repo, or a checkout mounted with
# DOCKER_ARGS="-v /path/to/tree:/tree:ro") and the cache. Details: test/perceptual/README.md.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
IMAGE=${IMAGE:-ghcr.io/cataphract/liblc3-esp-quality}
WORK=${XDG_CACHE_HOME:-$HOME/.cache}/liblc3-esp-quality
while true; do
    case $1 in
    -i) IMAGE=$2; shift 2 ;;
    -w) WORK=$2; shift 2 ;;
    *) break ;;
    esac
done

if ! docker image inspect "$IMAGE" >/dev/null 2>&1 && ! docker pull "$IMAGE" >/dev/null 2>&1; then
    echo "image $IMAGE cannot be pulled: building it from $HERE/docker/quality-tools (about an hour)" >&2
    docker build -t "$IMAGE" "$HERE/docker/quality-tools"
fi

mkdir -p "$WORK"
CONFIG=
case $1 in
*.json) CONFIG="-v $(realpath "$1"):/config.json:ro"; shift; set -- /config.json "$@" ;;
esac
# shellcheck disable=SC2086
exec docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$REPO":/repo:ro -v "$WORK":/work $CONFIG $DOCKER_ARGS \
    "$IMAGE" python3 /repo/test/perceptual/run_eval.py -w /work "$@"
