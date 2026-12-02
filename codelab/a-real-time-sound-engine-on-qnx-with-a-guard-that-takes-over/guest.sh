#!/bin/sh
set -eu
cd /tmp/qcv
capture=/dev/shmem/qcv-lab
guard_log=$capture-guard.log
engine=
replay=

stop_replay() {
    if [ -n "$replay" ]; then
        kill "$replay" 2>/dev/null || :
        wait "$replay" 2>/dev/null || :
        replay=
    fi
}

stop_test() {
    stop_replay
    if [ -n "$engine" ]; then
        kill -KILL "$engine" 2>/dev/null || :
        wait "$engine" 2>/dev/null || :
    fi
}

replay_speed() {
    printf '1 %s drive 0 1\n' "$1" >seed.cycle
    ./avas-vehicle --replay seed.cycle
    awk -v speed="$1" 'BEGIN { for (i=0; i<100; i++) print 50, speed, "drive", 0, 1 }' >hold.cycle
    ./avas-vehicle --replay hold.cycle &
    replay=$!
}

measure_speed() {
    label=$1
    speed=$2
    replay_speed "$speed"
    ./avas-engine "$capture-$label.pcm" 2 un.design un_r138_01.profile >"$capture-engine.log"
    stop_replay
    awk -v speed="$speed" '
        $1 == "engine" && $3 == "speed_milli_kmh=" speed {
            print "Engine capture:", speed / 1000, "km/h,", substr($2, 8), "blocks"
            found = 1
        }
        END { exit !found }
    ' "$capture-engine.log"
}

case "${1:-}" in
    start)
        nohup ./avas-vehicle </dev/null >"$capture-vehicle.log" 2>&1 &
        waitfor /dev/vehicle 8
        echo 'Vehicle signals ready at /dev/vehicle'
        nohup ./avas-guard "$capture-guard.pcm" un_r138_01.profile </dev/null >"$guard_log" 2>&1 &
        echo "$!" >guard.pid
        tries=0
        until grep -q '^guard ready$' "$guard_log"; do
            kill -0 "$!" 2>/dev/null && [ "$tries" -lt 80 ] || exit 1
            tries=$((tries + 1))
            sleep 0.1
        done
        grep '^guard ready$' "$guard_log"
        ;;
    pitch)
        trap 'stop_test' EXIT
        measure_speed slow 5000
        measure_speed fast 20000
        ./avas-meter "$capture-slow.pcm" 5 "$capture-fast.pcm" 20 >pitch.csv
        awk -F, '
            $1 == "pitch_Hz" { print; pitch = ($2 + 0 > 0 && $3 + 0 > $2 + 0) }
            $1 == "pitch_slope_pct_per_kmh" { print; slope = ($2 + 0 > 0) }
            END { exit !(pitch && slope) }
        ' pitch.csv
        ;;
    takeover)
        trap 'stop_test' EXIT
        replay_speed 5000
        first=$(($(wc -l <"$guard_log") + 1))
        rm -f "$capture-stop.pcm"
        ./avas-engine "$capture-stop.pcm" 4 un.design un_r138_01.profile >"$capture-engine.log" &
        engine=$!
        waitfor "$capture-stop.pcm" 3
        tries=0
        until [ "$(wc -c <"$capture-stop.pcm")" -ge 8192 ]; do
            kill -0 "$engine" && [ "$tries" -lt 30 ] || exit 1
            tries=$((tries + 1))
            sleep 0.01
        done
        stopped=$(./stop-engine "$engine")
        wait "$engine" 2>/dev/null || :
        engine=
        tries=0
        until tail -n "+$first" "$guard_log" | grep -q '^guard disconnected$'; do
            [ "$tries" -lt 30 ] || exit 1
            tries=$((tries + 1))
            sleep 0.01
        done
        event=$(tail -n "+$first" "$guard_log" | awk -v stopped="$stopped" '
            $1 == "guard" && $2 == "backup" && ($3 == "disconnect" || $3 == "timeout") {
                completed = substr($4, 14)
                block = substr($5, 7)
                pulses = substr($6, 8)
                if (completed + 0 >= stopped + 0 && pulses + 0 > 0) {
                    printf "%s %.0f %s", $3, completed - stopped, block
                    found = 1
                    exit
                }
            }
            END { exit !found }
        ')
        read -r reason gap block <<EOF
$event
EOF
        printf 'Guard backup: %s, stop to first backup write=%s ns, limit=10666666 ns\n' "$reason" "$gap"
        [ "$gap" -le 10666666 ]
        tries=0
        until [ "$(wc -c <"$capture-guard.pcm")" -ge "$(((block + 32) * 1024))" ]; do
            [ "$tries" -lt 30 ] || exit 1
            tries=$((tries + 1))
            sleep 0.02
        done
        kill "$(cat guard.pid)"
        dd if="$capture-guard.pcm" of="$capture-backup.pcm" bs=1024 skip="$block" count=32 2>/dev/null
        ./avas-meter "$capture-backup.pcm" >backup.csv
        awk -F, '
            $1 == "band_500_Hz_dBFS" { print; low = ($2 + 0 > -22 && $2 + 0 < 0) }
            $1 == "band_1000_Hz_dBFS" { print; high = ($2 + 0 > -22 && $2 + 0 < 0) }
            END { exit !(low && high) }
        ' backup.csv
        ;;
    *) exit 2 ;;
esac
