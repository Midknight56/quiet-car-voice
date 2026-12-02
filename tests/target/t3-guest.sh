#!/bin/sh
set -eu
cd /tmp/qcv
chmod 755 t3-probe
./avas-vehicle >t3-vehicle.log 2>&1 &
vehicle=$!
trap 'kill "$vehicle" 2>/dev/null || :; wait "$vehicle" 2>/dev/null || :' EXIT
waitfor /dev/vehicle 8 || { cat t3-vehicle.log; exit 1; }
./t3-probe
echo 'T3 PASS'
