#!/bin/sh
# Executed as root on a fresh guest. All output stays under /tmp.
set -eu
cd /tmp/qcv
./avas-vehicle 13750 >vehicle.log 2>&1 &
vehicle=$!
./avas-guard >guard.log 2>&1 &
guard=$!
trap 'kill "$guard" "$vehicle" 2>/dev/null || :; wait || :' EXIT
if ! waitfor /dev/vehicle 8; then
    cat vehicle.log guard.log
    exit 1
fi
tries=0
until grep -q '^guard ready$' guard.log; do
    if ! kill -0 "$guard" || [ "$tries" -ge 8 ]; then cat guard.log; exit 1; fi
    tries=$((tries + 1))
    sleep 1
done
./avas-engine capture.pcm 5 >engine.log 2>&1 || { cat engine.log guard.log; exit 1; }
cat engine.log guard.log
wc -c <capture.pcm | awk '{print "bytes=" $1}'
