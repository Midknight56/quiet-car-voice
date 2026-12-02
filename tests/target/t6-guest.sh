#!/bin/sh
set -eu
cd /tmp/qcv/t6
audio=/dev/shmem/qcv-t6-engine.pcm
backup=/dev/shmem/qcv-t6-backup.pcm
stop() {
    for service in studio guard vehicle; do
        if [ -s "$service.pid" ]; then
            read -r pid <"$service.pid"
            kill "$pid" 2>/dev/null || :
            rm -f "$service.pid"
        fi
    done
    tries=0
    while [ -e /dev/vehicle ] && [ "$tries" -lt 8 ]; do
        tries=$((tries + 1))
        sleep 1
    done
    rm -f "$audio" "$backup"
    [ ! -e /dev/vehicle ]
}

ready() {
    tries=0
    until grep -q "$1" "$2"; do
        if ! kill -0 "$3" || [ "$tries" -ge 8 ]; then
            cat "$2"
            return 1
        fi
        tries=$((tries + 1))
        sleep 1
    done
}

capture() {
    speed=$1 gear=$2 seconds=$3
    printf '1 %s %s 0 1\n' "$speed" "$gear" >seed.cycle
    ../avas-vehicle --replay seed.cycle
    awk -v speed="$speed" -v gear="$gear" 'BEGIN {for (i=0; i<60; i++) print 100, speed, gear, 0, 1}' >hold.cycle
    ../avas-vehicle --replay hold.cycle &
    writer=$!
    engine=
    trap 'kill "$writer" ${engine:+"$engine"} 2>/dev/null || :; wait || :' EXIT
    before=$(wc -c <"$backup")
    lines=$(wc -l <guard.log)
    rm -f "$audio"
    ../avas-engine "$audio" "$seconds" approved.design \
        "$(awk -F= '$1=="market" {sub(/\r$/, "", $2); print $2 ".profile"}' approved.design)" >engine.log 2>&1 &
    engine=$!
    waitfor "$audio" 5 || { cat engine.log; return 1; }
    kill -0 "$engine"
    echo "T6 capture running $engine"
    if ! wait "$engine"; then cat engine.log; return 1; fi
    engine=
    kill "$writer" 2>/dev/null || :
    wait "$writer" 2>/dev/null || :
    trap - EXIT

    expected=$(((seconds * 48000 + 255) / 256))
    [ "$(wc -c <"$audio")" -eq "$((expected * 1024))" ] || { echo 'Unexpected capture size'; return 1; }
    awk -v blocks="$expected" -v speed="$speed" '
        $1=="engine" && $2=="blocks=" blocks && $3=="speed_milli_kmh=" speed { found++ }
        END { exit found != 1 }' engine.log
    tail -n "+$((lines + 1))" guard.log | awk -v blocks="$expected" '
        $1=="guard" && $2=="pulses=" blocks && $4=="sequence_errors=0" { found++ }
        $1=="guard" && $2=="backup" { print "backup_reason," $3 }
        END { exit found != 1 }'
    echo "backup_bytes,$(($(wc -c <"$backup") - before))"
    ../avas-meter "$audio"
}

case "${1:-}" in
    start)
        trap 'stop' EXIT
        cp un.design approved.design
        nohup ../avas-vehicle >vehicle.log 2>&1 </dev/null &
        echo "$!" >vehicle.pid
        waitfor /dev/vehicle 8
        nohup ../avas-guard "$backup" >guard.log 2>&1 </dev/null &
        echo "$!" >guard.pid
        ready '^guard ready$' guard.log "$!"
        nohup ../avas-studio 8080 . approved.design "$audio" "$backup" >studio.log 2>&1 </dev/null &
        echo "$!" >studio.pid
        ready '^Studio listening' studio.log "$!"
        trap - EXIT
        ;;
    capture) shift; capture "$@" ;;
    stop) stop ;;
    *) exit 2 ;;
esac
