#!/bin/sh
set -eu
cd /tmp/qcv/run

stop_service() {
    [ -s "$1.pid" ] || return 0
    read -r pid <"$1.pid"
    case "$pid" in ''|*[!0-9]*) return 1 ;; esac
    [ "$pid" -gt 1 ] || return 1
    if kill -0 "$pid" 2>/dev/null; then
        kill "$pid" 2>/dev/null || :
        tries=0
        while kill -0 "$pid" 2>/dev/null; do
            [ "$tries" -lt 40 ] || { printf 'Could not stop %s\n' "$1" >&2; return 1; }
            tries=$((tries + 1))
            sleep 0.1
        done
    fi
    rm -f "$1.pid"
}

stop() {
    result=0
    for service in engine studio guard vehicle; do stop_service "$service" || result=1; done
    [ "$result" -eq 0 ]
}

launch() {
    service=$1
    shift
    nohup "./avas-$service" "$@" >"$service.log" 2>&1 </dev/null &
    echo "$!" >"$service.pid"
}

require_live() {
    if ! kill -0 "$(cat "$1.pid")" 2>/dev/null || [ "$tries" -ge 80 ]; then
        printf '%s did not become ready. See %s/%s.log\n' "$1" "$PWD" "$1" >&2
        return 1
    fi
}

ready() {
    tries=0
    until grep -q "$2" "$1.log"; do
        require_live "$1" || return 1
        tries=$((tries + 1))
        sleep 0.1
    done
    require_live "$1"
}

session_count() { awk '/^guard session market=/ { count++ } END { print count+0 }' guard.log; }

restart_engine() {
    stop_service engine
    cp approved.design active.design.new
    mv -f active.design.new active.design
    before=$(session_count)
    read -r output <engine.output
    launch engine "$output" 3600 active.design
    tries=0
    until [ "$(session_count)" -gt "$before" ]; do
        require_live engine || return 1
        tries=$((tries + 1))
        sleep 0.1
    done
    require_live engine
}

case "${1:-}" in
    start)
        trap 'stop' EXIT
        trap 'exit 130' INT TERM
        mkdir -p profiles
        for profile in un_r138_01.profile us_fmvss_141.profile; do
            ln -sf "../$profile" "profiles/$profile"
        done
        [ -f approved.design ] || cp glass.design approved.design
        case "${2:-}" in
            file) engine=engine.pcm; guard=guard.pcm ;;
            sound) engine=pcm:pcmPreferredp; guard=$engine; rm -f engine.pcm guard.pcm ;;
            *) exit 2 ;;
        esac
        printf '%s\n' "$engine" >engine.output
        launch vehicle
        waitfor /dev/vehicle 8
        launch guard "$guard" --design active.design
        ready guard '^guard ready$'
        restart_engine
        launch studio 8080 . approved.design engine.pcm guard.pcm
        ready studio '^Studio listening'
        trap - EXIT
        ;;
    restart-engine) restart_engine ;;
    stop) stop ;;
    load-sound)
        slay -f io-snd 2>/dev/null || :
        nohup io-snd -c /tmp/io_snd_virtio.conf </dev/null >/tmp/vsnd-start.log 2>&1 &
        waitfor /dev/snd/controlC0 5 || {
            echo 'Sound device unavailable. Boot the guest with qvm up GUEST --sound.' >&2
            exit 1
        }
        ;;
    *) exit 2 ;;
esac
