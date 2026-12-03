#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
root=$PWD
[[ $# == 1 && $1 == quiet-car-voice-g7[0-9] ]] || exit 2
machine=$1
: "${QNX_TARGET:?Load the target build environment first}"

work=$(mktemp -d)
owned=0
guest() { bash "$root/tools/qvm" "$@"; }
active_guests() { guest list 2>/dev/null | awk '$2 == "active" { count++ } END { print count+0 }'; }
cleanup() {
    if ((owned)); then guest down "$machine"; fi
    rm -rf -- "$work"
}
trap cleanup EXIT
trap 'exit 130' INT TERM

cc=(qcc -Vgcc_ntox86_64 -std=gnu11 -Wall -Wextra -Werror -O2 -Iinclude -Isrc/dsp)
guard=(-D_QNX_SOURCE -DAVAS_ENABLE_SOUND src/guard/*.c src/engine/sound_sink.c
    tests/target/t11-priority-guard.c -Wl,--wrap=avas_sink_open_output)
"${cc[@]}" "${guard[@]}" -lasound -o "$work/guard"
"${cc[@]}" "${guard[@]}" -DT11_NORMAL_PRIORITY -Wl,--wrap=sched_setscheduler \
    -lasound -o "$work/guard-normal"
"${cc[@]}" tests/target/t11-priority-probe.c -o "$work/probe"
"${cc[@]}" probes/4-C3/cpuhog.c -o "$work/cpuhog"

echo "T11 active guests on the PC before boot: $(active_guests)"
if guest up "$machine" --cpus 2 >"$work/start" 2>&1; then
    owned=1
else
    if grep -Eq 'did not answer ssh|stopped while booting|start failed' "$work/start"; then
        owned=1
    fi
    echo 'T11 could not start its test guest' >&2
    exit 1
fi

remote=/tmp/priority-test
guest ssh "$machine" mkdir -p "$remote"
guest put "$machine" "$work/guard" "$work/guard-normal" "$work/probe" "$work/cpuhog" \
    tests/target/t11-priority-guest.sh profiles/un_r138_01.profile "$remote/"
guest sudo "$machine" sh "$remote/t11-priority-guest.sh" "$remote" >"$work/run" 2>&1 || {
    awk '!/^STOP,/' "$work/run"
    exit 1
}
cat "$work/run"
echo "T11 active guests on the PC after the run: $(active_guests)"
awk -F, '
    $1 == "STOP" {
        mode = $2
        if ((mode != "normal" && mode != "fifo") || $3 != ++count[mode] || $4 !~ /^[0-9]+$/)
            invalid = 1
        if ($4 <= 10666666) ++fits[mode]
        if ($4 > worst[mode]) worst[mode] = $4
    }
    END {
        if (invalid || count["fifo"] != 1000 || count["normal"] != 1000) {
            print "T11 FAIL: expected 1000 numbered stops for each priority" > "/dev/stderr"
            exit 1
        }
        print "SUMMARY,guard,within_limit,stops,longest_gap_ns"
        printf "SUMMARY,fifo,%d,%d,%d\n", fits["fifo"], count["fifo"], worst["fifo"]
        printf "SUMMARY,normal,%d,%d,%d\n", fits["normal"], count["normal"], worst["normal"]
        print "T11 PASS: both cases recorded all 1000 stops"
    }
' "$work/run"
