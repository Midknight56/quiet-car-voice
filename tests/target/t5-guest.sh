#!/bin/sh
set -eu
programs=/tmp/qcv
mode=${1:-base}
chmod 755 "$programs/t5-probe"
cd /dev/shmem
echo 'T5 captures to separate files in guest memory.'
vehicle=
guard=
cleanup() {
    for pid in "$guard" "$vehicle"; do
        [ -z "$pid" ] || kill "$pid" 2>/dev/null || :
    done
    wait || :
}
trap cleanup EXIT
if [ "$mode" = band ]; then
    "$programs/avas-vehicle" >t5-vehicle.log 2>&1 &
    vehicle=$!
    waitfor /dev/vehicle 8 || { cat t5-vehicle.log; exit 1; }
fi
"$programs/avas-guard" t5-backup.pcm "$programs/un_r138_01.profile" >t5-guard.log 2>&1 &
guard=$!
tries=0
until grep -q '^guard ready$' t5-guard.log; do
    if ! kill -0 "$guard" || [ "$tries" -ge 8 ]; then cat t5-guard.log; exit 1; fi
    tries=$((tries + 1))
    sleep 1
done
if [ "$mode" = band ]; then
    if "$programs/t5-probe" band; then
        echo 'T5 vehicle band PASS'
        exit 0
    else
        probe_status=$?
        tail -n 12 t5-guard.log
        exit "$probe_status"
    fi
fi
probe_status=0
"$programs/t5-probe" || probe_status=$?
if [ "$probe_status" -ne 0 ]; then
    tail -n 12 t5-guard.log
fi
"$programs/avas-meter" t5-backup.pcm | awk -F, '
    $1 == "band_500_Hz_dBFS"  { low = $2 + 0; lows++ }
    $1 == "band_1000_Hz_dBFS" { high = $2 + 0; highs++ }
    END {
        ok = lows == 1 && highs == 1 && low > -22 && high > -22 && low < 0 && high < 0
        printf "T5 backup bands: 500 Hz %s dBFS, 1000 Hz %s dBFS\n", low, high
        print ok ? "T5 backup bands PASS" : "T5 RED: backup band check"
        exit !ok
    }'
if [ "$probe_status" -ne 0 ]; then exit "$probe_status"; fi
echo 'T5 PASS'
