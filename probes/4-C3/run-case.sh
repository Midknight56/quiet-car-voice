#!/bin/sh
# Run on the guest. The arguments are block count, size, priority, hog count,
# hog CPU mask, and render CPU mask. Use "all" for an unrestricted mask.
set -e
cd /tmp/check4c3

blocks="$1"
size="$2"
priority="$3"
threads="$4"
hog_mask="$5"
render_mask="$6"
hog_pid=
launcher_pid=

cleanup() {
    if [ -z "$hog_pid" ] && [ -n "$launcher_pid" ]; then
        hog_pid="$(sed -n 's/^HOG .* pid=\([0-9][0-9]*\)$/\1/p' hog.log)"
    fi
    if [ -n "$hog_pid" ]; then
        kill "$hog_pid" 2>/dev/null || :
    fi
    if [ -n "$launcher_pid" ]; then
        kill "$launcher_pid" 2>/dev/null || :
        wait "$launcher_pid" 2>/dev/null || :
    fi
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

printf 'CASE blocks=%s size=%s priority=%s hog_threads=%s hog_mask=%s render_mask=%s\n' \
    "$blocks" "$size" "$priority" "$threads" "$hog_mask" "$render_mask"

if [ "$threads" -gt 0 ]; then
    : >hog.log
    if [ "$hog_mask" = all ]; then
        ./cpuhog "$threads" >hog.log 2>&1 &
    else
        on -R "$hog_mask" ./cpuhog "$threads" >hog.log 2>&1 &
    fi
    launcher_pid=$!
    for attempt in 1 2 3 4 5; do
        hog_pid="$(sed -n 's/^HOG .* pid=\([0-9][0-9]*\)$/\1/p' hog.log)"
        [ -n "$hog_pid" ] && break
        sleep 1
    done
    cat hog.log
    if [ -z "$hog_pid" ] || ! kill -0 "$hog_pid"; then
        echo 'FAIL: hog did not start' >&2
        exit 1
    fi
    if [ "$hog_mask" != all ]; then
        pidin -p "$hog_pid" rmasks
    fi
fi

if [ "$render_mask" = all ]; then
    ./blockloop -n "$blocks" -b "$size" -p "$priority"
else
    on -R "$render_mask" ./blockloop -n "$blocks" -b "$size" -p "$priority"
fi
