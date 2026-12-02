#!/bin/sh
set -eu
cd /tmp/qcv
engine=
replay=
guard=
vehicle=
stop() {
    for pid in "$@"; do
        [ -n "$pid" ] || continue
        kill "$pid" 2>/dev/null || :
        wait "$pid" 2>/dev/null || :
    done
}
report() {
    label=$1 log=$2
    awk -v label="$label" '
        /^sound sink overruns=[0-9]+ underruns=[0-9]+$/ { stats=$0 }
        END { if (stats) print label, stats; else exit 1 }
    ' "$log" || { echo "T9 RED: missing sound sink counts for $label"; cat "$log"; return 1; }
}
cleanup() { stop "$engine" "$replay" "$guard" "$vehicle"; }
trap cleanup EXIT
./avas-vehicle 5000 >t9-vehicle.log 2>&1 &
vehicle=$!
waitfor /dev/vehicle 8
./avas-guard pcm:pcmPreferredp un_r138_01.profile >t9-guard.log 2>t9-guard-counts.log &
guard=$!
tries=0
until grep -q '^guard ready$' t9-guard.log; do
    if ! kill -0 "$guard" || [ "$tries" -ge 8 ]; then cat t9-guard.log t9-guard-counts.log; exit 1; fi
    tries=$((tries + 1))
    sleep 1
done

awk 'BEGIN {
    for (speed = 5; speed <= 20; speed += 5)
        for (i = 0; i < (speed == 20 ? 140 : 40); ++i)
            print 50, speed * 1000, "drive 0 1"
}' >t9.cycle
./avas-vehicle --replay t9.cycle >t9-replay.log 2>&1 &
replay=$!
./avas-engine pcm:pcmPreferredp 15 t4.design un_r138_01.profile >t9-engine.log 2>t9-engine-counts.log &
engine=$!
sleep 9
lines=$(wc -l <t9-guard.log)
kill -KILL "$engine" 2>/dev/null || { cat t9-engine.log t9-engine-counts.log; exit 1; }
echo 'T9 sent the kill signal to the live engine'
status=0
wait "$engine" 2>/dev/null || status=$?
engine=
[ "$status" -eq 137 ] || { cat t9-engine.log t9-engine-counts.log; exit 1; }
sleep 2
tail -n "+$((lines + 1))" t9-guard.log >t9-handover.log
grep -q '^guard disconnected$' t9-handover.log &&
    grep -q '^guard backup ' t9-handover.log || { cat t9-handover.log; exit 1; }
echo 'T9 guard generated backup after the kill'
report engine t9-engine-counts.log
kill -0 "$guard" || { cat t9-guard.log t9-guard-counts.log; exit 1; }
report guard t9-guard-counts.log
