#!/bin/sh
set -eu
programs=$1
guard=
loaders=

cleanup() {
    for pid in $guard $loaders; do
        kill "$pid" 2>/dev/null || :
    done
    wait || :
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

chmod 755 "$programs/guard" "$programs/guard-normal" "$programs/probe" "$programs/cpuhog"
cd /dev/shmem

start_load() {
    processors=$("$programs/probe" cpus)
    if [ "$processors" -ne 2 ]; then
        echo 'T11 FAIL: expected two guest processors' >&2
        exit 1
    fi
    cpu=0
    while [ "$cpu" -lt "$processors" ]; do
        mask=$((1 << cpu))
        on -p 11 -R "$mask" "$programs/cpuhog" 1 16 4 >"hog.$cpu.log" 2>&1 &
        loader=$!
        loaders="$loaders $loader"
        for attempt in 1 2 3 4 5; do
            if grep -q '^HOG threads=1 priority=11 ' "hog.$cpu.log"; then break; fi
            kill -0 "$loader"
            sleep 1
        done
        if ! grep -q '^HOG threads=1 priority=11 ' "hog.$cpu.log"; then
            echo 'T11 FAIL: processor load priority was not verified' >&2
            cat "hog.$cpu.log" >&2
            exit 1
        fi
        printf 'T11 load processor %s priority 11, 16 ms busy and 4 ms available\n' "$cpu"
        cpu=$((cpu + 1))
    done
}

run_case() {
    mode=$1
    program=$2
    "$programs/$program" t5-backup.pcm "$programs/un_r138_01.profile" >t5-guard.log 2>&1 &
    guard=$!
    for attempt in 1 2 3 4 5; do
        if grep -q '^guard ready$' t5-guard.log; then break; fi
        kill -0 "$guard"
        sleep 1
    done
    if ! grep -q '^guard ready$' t5-guard.log; then
        echo 'T11 FAIL: guard did not become ready' >&2
        exit 1
    fi
    "$programs/probe" check "$mode" "$guard"
    if ! "$programs/probe" stops "$mode" 2>probe-errors.log; then
        tail -n 10 probe-errors.log >&2
        tail -n 20 t5-guard.log >&2
        exit 1
    fi
    for loader in $loaders; do kill -0 "$loader"; done
    kill "$guard"
    wait "$guard" 2>/dev/null || :
    guard=
}

start_load
run_case normal guard-normal
run_case fifo guard
