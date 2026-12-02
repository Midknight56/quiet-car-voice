#!/bin/sh
set -eu
cd /tmp/qcv/studio
stop() {
    for service in engine studio guard vehicle; do
        if [ -r "$service.pid" ]; then
            read -r pid <"$service.pid"
            kill "$pid" 2>/dev/null || :
            rm -f "$service.pid"
        fi
    done
}
snapshot() {
    blocks=$(($(wc -c <engine.pcm) / 1024))
    [ "$blocks" -ge 16 ] || return 1
    dd if=engine.pcm of="$1" bs=1024 skip=$((blocks - 16)) count=16 2>/dev/null
}
case "${1:-}" in
    start)
        trap 'stop' EXIT
        rm -f approved.design engine.pcm guard.pcm
        chmod 755 avas-studio
        nohup ../avas-vehicle >vehicle.log 2>&1 </dev/null &
        echo "$!" >vehicle.pid
        waitfor /dev/vehicle 8
        nohup ./avas-studio 8080 . approved.design engine.pcm guard.pcm >studio.log 2>&1 </dev/null &
        echo "$!" >studio.pid
        tries=0
        until grep -q '^Studio listening' studio.log; do
            if [ "$tries" -ge 8 ] || ! kill -0 "$(cat studio.pid)"; then
                cat studio.log
                exit 1
            fi
            tries=$((tries + 1))
            sleep 1
        done
        trap - EXIT
        ;;
    engine)
        usage=$(../avas-engine 2>&1 || :)
        case "$usage" in
            *DESIGN*) ;;
            *) echo 'Engine design input is pending on this branch'; exit 3 ;;
        esac
        nohup ../avas-guard guard.pcm >guard.log 2>&1 </dev/null &
        echo "$!" >guard.pid
        tries=0
        until grep -qi 'guard ready' guard.log; do
            if [ "$tries" -ge 8 ] || ! kill -0 "$(cat guard.pid)"; then
                cat guard.log
                exit 1
            fi
            tries=$((tries + 1))
            sleep 1
        done
        nohup ../avas-engine engine.pcm 120 approved.design un_r138_01.profile >engine.log 2>&1 </dev/null &
        echo "$!" >engine.pid
        waitfor engine.pcm 8
        tries=0
        until snapshot speed5.pcm; do
            if [ "$tries" -ge 5 ] || ! kill -0 "$(cat engine.pid)"; then
                echo 'No usable 5 km/h engine capture'
                exit 1
            fi
            tries=$((tries + 1))
            sleep 1
        done
        ;;
    verify)
        snapshot speed20.pcm
        ../avas-meter speed5.pcm 5 speed20.pcm 20 | awk -F, '
            $1 == "pitch_Hz" {
                if ($2 < 438 || $2 > 442 || $3 < 504 || $3 > 508) exit 1
                found = 1
            }
            END { if (!found) exit 1 }
        '
        ;;
    takeover)
        test -r engine.pid || exit 3
        read -r pid <engine.pid
        kill -KILL "$pid"
        rm -f engine.pid
        ;;
    stop) stop ;;
    *) exit 2 ;;
esac
