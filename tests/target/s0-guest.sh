#!/bin/sh
# Executed as root on a fresh guest. All output stays under /tmp.
set -eu
cd /tmp/qcv
./avas-vehicle 13750 >vehicle.log 2>&1 &
vehicle=$!
./avas-guard >guard.log 2>&1 &
guard=$!
trap 'kill "$guard" "$vehicle" 2>/dev/null || :; wait || :' EXIT
if ! waitfor /dev/vehicle 8 || ! waitfor /dev/name/local/avas_guard 8; then
    cat vehicle.log guard.log
    exit 1
fi
./avas-engine capture.pcm 5 >engine.log 2>&1 || { cat engine.log guard.log; exit 1; }
cat engine.log guard.log
wc -c <capture.pcm | awk '{print "bytes=" $1}'
