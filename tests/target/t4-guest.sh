#!/bin/sh
set -eu
cd /tmp/qcv
chmod 755 t4-probe
vehicle=
guard=
writer=
reader=
cleanup() {
    for pid in "$reader" "$writer" "$guard" "$vehicle"; do
        [ -z "$pid" ] || kill "$pid" 2>/dev/null || :
    done
    wait || :
}
trap cleanup EXIT
./avas-vehicle >t4-vehicle.log 2>&1 &
vehicle=$!
./t4-probe guard >t4-guard.log 2>&1 &
guard=$!
waitfor /dev/vehicle 8 || { echo 'T4 RED: vehicle did not become ready'; exit 1; }
tries=0
until grep -q '^ready$' t4-guard.log; do
    if ! kill -0 "$guard" || [ "$tries" -ge 8 ]; then cat t4-guard.log; exit 1; fi
    tries=$((tries + 1))
    sleep 1
done

result=0
run_case() {
    label=$1 speed=$2 seconds=$3 mode=$4
    before=$(wc -l <t4-guard.log)
    ./t4-probe sample "$speed" once || return 1
    if [ "$mode" != stale ]; then
        ./t4-probe sample "$speed" repeat &
        writer=$!
    fi
    code=0
    set -- t4.design profiles/un_r138_01.profile
    if [ "$label" = 5 ]; then set -- t4.design; fi
    if [ "$mode" = error ]; then
        rm -f t4-write.pipe
        mkfifo t4-write.pipe || return 1
        ./t4-probe read-one t4-write.pipe "t4-$label.pcm" &
        reader=$!
        ./avas-engine t4-write.pipe "$seconds" "$@" \
            >"t4-$label.log" 2>&1 || code=$?
    else
        ./avas-engine "t4-$label.pcm" "$seconds" "$@" \
            >"t4-$label.log" 2>&1 || code=$?
    fi
    if [ -n "$writer" ]; then
        kill "$writer" 2>/dev/null || :
        wait "$writer" 2>/dev/null || :
        writer=
    fi
    if [ "$mode" = error ]; then
        if [ "$code" -ne 1 ] || ! grep -q '^write capture:' "t4-$label.log"; then
            echo 'T4 RED: expected capture write error'
            cat "t4-$label.log"
            return 1
        fi
        wait "$reader" || return 1
        reader=
    elif [ "$code" -ne 0 ]; then
        echo "T4 RED: capture $label exited $code"
        cat "t4-$label.log"
        return 1
    elif ! grep -Eq '^engine blocks=.* late_blocks=[0-9]+ worst_late_ns=[0-9]+$' "t4-$label.log"; then
        echo "T4 RED: late block report missing for $label"
        return 1
    fi
    tries=0
    while [ "$(wc -l <t4-guard.log)" -le "$before" ]; do
        if ! kill -0 "$guard" || [ "$tries" -ge 8 ]; then
            echo 'T4 RED: guard did not record the session'
            cat t4-guard.log
            return 1
        fi
        tries=$((tries + 1))
        sleep 1
    done
    tail -n 1 t4-guard.log >"t4-$label.pulses"
    ./t4-probe verify "$mode" "t4-$label.pcm" "t4-$label.pulses" "t4-$label.log" "$seconds" || return 1
    echo "T4 PASS: $label capture and pulses"
}

for speed in 5 10 15 20; do
    run_case "$speed" "$((speed * 1000))" 1 tone || result=1
done
run_case limit 20001 1 silence || result=1
run_case stale 10000 2 stale || result=1
run_case write 10000 1 error || result=1
rm -f t4-refused.pcm
before=$(wc -l <t4-guard.log)
code=0
./avas-engine t4-refused.pcm 1 t4.design profiles/us_fmvss_141.profile >t4-refused.log 2>&1 || code=$?
if [ "$code" -eq 1 ] && [ ! -e t4-refused.pcm ] &&
    [ "$(wc -l <t4-guard.log)" -eq "$before" ] && grep -q '^design refused:' t4-refused.log; then
    echo 'T4 PASS: mismatched design refused before capture'
else
    cat t4-refused.log
    echo 'T4 RED: mismatched design refusal'
    result=1
fi
./t4-probe sound || result=1
if ./t4-probe sheet; then
    echo 'T4 PASS: pitch and band sheet'
else
    result=1
fi
exit "$result"
