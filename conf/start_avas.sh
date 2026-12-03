#!/bin/sh
set -eu
umask 022
export PATH=/proc/boot:/bin:/usr/bin:/usr/sbin
boot=/dev/shmem/avas-boot
exec >"$boot-start.log" 2>&1
: >"$boot-order.log"
pids=

cleanup() {
    for pid in $pids; do kill "$pid" 2>/dev/null || :; done
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

launch() {
    service=$1
    shift
    nohup "$@" </dev/null >"$boot-$service.log" 2>&1 &
    pid=$!
    pids="$pid $pids"
    printf '%s\n' "$service" >>"$boot-order.log"
}

ready() {
    if ! waitfor "$1" 8 || ! kill -0 "$pid" 2>/dev/null; then
        printf '%s did not become ready. See %s-%s.log\n' "$service" "$boot" "$service" >&2
        exit 1
    fi
}

launch vehicle on -p 10 /usr/bin/avas-vehicle
ready /dev/vehicle
launch guard /usr/bin/avas-guard "$boot-guard.pcm"
ready /dev/name/local/avas_guard
launch engine /usr/bin/avas-engine "$boot-engine.pcm" 3600
ready "$boot-engine.pcm"

trap - EXIT
