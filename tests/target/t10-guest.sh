#!/bin/sh
set -eu
cd /tmp/qcv/run

bytes() { wc -c <guard.pcm; }
running() {
    kill -0 "$(cat engine.pid)" && [ "$(wc -c <engine.pcm)" -ge 16384 ]
}

case "$1" in
    running)
        running
        exit
        ;;
    stopped|follow) ;;
    *) exit 2 ;;
esac

stage=$1 speed=$2 expected=$3
awk -v speed="$speed" 'BEGIN {for (i=0; i<40; i++) print 50, speed, "drive 0 1"}' >t10.cycle
./avas-vehicle --replay t10.cycle &
writer=$!
trap 'kill "$writer" 2>/dev/null || :; wait "$writer" 2>/dev/null || :' EXIT
before=$(bytes)
if [ "$stage" = stopped ]; then
    sleep 0.25
    running
    before=$(bytes)
    kill -KILL "$(cat engine.pid)"
fi
sleep 0.4
kill -0 "$writer"
kill -0 "$(cat guard.pid)"
written=$(($(bytes) - before))
printf 'T10 %s at %s km/h, expected %s, guard wrote %s bytes\n' \
    "$stage" "$((speed / 1000))" "$expected" "$written"
case "$expected" in
    quiet) [ "$written" -eq 0 ] ;;
    sound) [ "$written" -ge 16384 ] ;;
    *) exit 2 ;;
esac
