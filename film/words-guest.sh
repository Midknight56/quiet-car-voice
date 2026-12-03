#!/bin/sh
set -eu
cd /tmp/qcv/run

launch() {
    service=$1
    shift
    nohup "./avas-$service" "$@" >"$service.log" 2>&1 </dev/null &
    echo "$!" >"$service.pid"
}

ready() {
    tries=0
    until grep -q "$2" "$1.log"; do
        kill -0 "$(cat "$1.pid")"
        [ "$tries" -lt 80 ] || exit 1
        tries=$((tries + 1))
        sleep 0.1
    done
}

draft() {
    awk '/^<\|im_start\|>user$/ {
        getline
        sub(/<\|im_end\|>$/, "")
        print "Description: " $0
    }' prompt.txt
    echo
    echo 'Drafting on the guest.'
    echo
    plugin=/usr/lib/llama.cpp/libggml-vulkan.so
    hidden=$plugin.film-disabled
    restore() {
        if [ -f "$hidden" ]; then mv "$hidden" "$plugin"; fi
        rm -f draft.pipe
    }
    trap restore EXIT
    trap 'exit 1' HUP INT TERM
    if [ -f "$plugin" ]; then mv "$plugin" "$hidden"; fi
    mkfifo draft.pipe
    OPENBLAS_NUM_THREADS=1 on -p 8 llama-completion -m model.gguf -t 4 -ngl 0 \
        -c 512 -n 128 --seed 1 --temp 0.2 --no-display-prompt -no-cnv \
        --grammar-file design.gbnf -f prompt.txt </dev/null >draft.pipe 2>generation.log &
    producer=$!
    tee draft.txt <draft.pipe
    wait "$producer"
    grep -q '^pitch_per_kmh = ' draft.txt
    echo 'Draft ready for the checker.'
}

play() {
    grep -qx '# proposal_source=guest' active.design
    mkdir -p profiles
    ln -sf ../un_r138_01.profile profiles/un_r138_01.profile
    launch vehicle 5000
    waitfor /dev/vehicle 8
    awk 'BEGIN { for (i=0; i<1200; ++i) print "50 5000 drive 0 1" }' >drive.cycle
    nohup ./avas-vehicle --replay drive.cycle >drive.log 2>&1 </dev/null &
    echo "$!" >drive.pid
    launch guard guard.pcm --design active.design
    ready guard '^guard ready$'
    ./avas-engine pcm:pcmPreferredp 4 active.design >engine.log 2>&1 </dev/null &
    engine=$!
    ready guard '^guard session market=UN$'
    kill -0 "$engine"
    echo 'Engine playing at 5 km/h.'
    wait "$engine"
    sh run-guest.sh stop
    kill "$(cat drive.pid)" 2>/dev/null || :
    echo 'Playback complete.'
}

case "${1:-}" in
    draft) draft ;;
    play) play ;;
    refusal)
        cp active.design accepted.design
        sed '/^noise_band = /d' draft.txt >invalid.draft
        echo 'Try the same draft without the noise band.'
        if ./avas-designer guest invalid.draft un_r138_01.profile active.design; then
            echo 'The incomplete draft was accepted.' >&2
            exit 1
        fi
        cmp active.design accepted.design
        echo 'Active design unchanged.'
        ;;
    *) exit 2 ;;
esac
