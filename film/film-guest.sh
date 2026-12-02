#!/bin/sh
set -eu
cd /tmp/qcv/run

case "${1:-}" in
    start)
        sh run-guest.sh start sound
        test -e /dev/vehicle
        echo 'Vehicle signals ready at /dev/vehicle'
        grep '^guard ready$' guard.log
        grep '^guard session market=' guard.log
        kill -0 "$(cat engine.pid)"
        echo 'Engine running. Sound output open.'
        ;;
    reload)
        sh run-guest.sh restart-engine
        grep '^name=City hum$' active.design
        ;;
    takeover)
        first=$(($(wc -l <guard.log) + 1))
        stopped=$(./stop-engine "$(cat engine.pid)")
        echo 'Engine stop sent'
        tries=0
        tail -n "+$first" guard.log >handover.log
        until grep -q '^guard backup \(disconnect\|timeout\) ' handover.log; do
            [ "$tries" -lt 40 ] || exit 1
            tries=$((tries + 1))
            sleep 0.05
            tail -n "+$first" guard.log >handover.log
        done
        grep '^guard disconnected$' handover.log
        event=$(grep '^guard backup ' handover.log | head -n 1)
        printf '%s\n' "$event"
        printf '%s\n' "$event" | awk -v stopped="$stopped" '
            $3 == "disconnect" || $3 == "timeout" {
                gap = substr($4, 14) - stopped
                if (gap < 0) exit 1
                printf "Stop to backup write: %.0f ns. Limit: 10666666 ns.\n", gap
                found = 1
            }
            END { if (!found) exit 1 }
        '
        ;;
    *) exit 2 ;;
esac
