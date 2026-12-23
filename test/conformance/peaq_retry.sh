#!/bin/sh
# peaq with a time limit: GstPEAQ sometimes hangs, using no processor time. A run that takes longer than PEAQ_LIMIT_S
# (default 120; a normal one takes seconds) is killed and repeated, three runs in all. Same arguments, output and exit
# status as peaq; 124 if every run hangs. Each hang is noted in PEAQ_HANG_LOG, if set.
for run in 1 2 3; do
    out=$(timeout -k 5 "${PEAQ_LIMIT_S:-120}" peaq "$@")
    status=$?
    if [ $status -ne 124 ] && [ $status -ne 137 ]; then
        printf '%s\n' "$out"
        exit $status
    fi
    [ -z "$PEAQ_HANG_LOG" ] || echo "run $run hung: peaq $*" >> "$PEAQ_HANG_LOG"
done
exit 124
