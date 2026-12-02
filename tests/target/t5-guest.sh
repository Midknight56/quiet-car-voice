#!/bin/sh
set -eu
programs=/tmp/qcv
chmod 755 "$programs/t5-probe"
cd /dev/shmem
echo 'T5 captures to separate files in guest memory.'
"$programs/avas-guard" t5-backup.pcm >t5-guard.log 2>&1 &
guard=$!
trap 'kill "$guard" 2>/dev/null || :; wait "$guard" 2>/dev/null || :' EXIT
tries=0
until grep -q '^guard ready$' t5-guard.log; do
    if ! kill -0 "$guard" || [ "$tries" -ge 8 ]; then cat t5-guard.log; exit 1; fi
    tries=$((tries + 1))
    sleep 1
done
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
