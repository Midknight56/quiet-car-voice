#!/bin/sh
set -eu
cd /tmp/qcv/t8

fail() { echo "T8 prompt $1: $2" >&2; exit 1; }
seed=$1
plugin=/usr/lib/llama.cpp/libggml-vulkan.so
if [ "$seed" = setup ]; then
    chmod 755 avas-designer t8-ab-cpu
    ./t8-ab-cpu --shape
    ./avas-designer host t8-valid.draft un_r138_01.profile active.design >&2
    if [ -e "$plugin" ]; then mv "$plugin" "$plugin.pass-rate-disabled"; fi
    awk 'BEGIN { for (i=0; i<200; ++i) print "50 5000 drive 0 1" }' >pass-rate.cycle
    exit
fi

vehicle= guard= writer=
cleanup() {
    for pid in $writer $guard $vehicle; do kill "$pid" 2>/dev/null || :; done
    wait || :
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

request=$(sed -n "${seed}p" t8-prompts.txt)
[ -n "$request" ] || fail "$seed" 'missing request'
awk -v request="$request" '
    { sub(/\r$/, "") }
    $0 == "<|im_start|>user" {
        if (++requests != 1) exit 1
        print
        if (getline != 1 || $0 !~ /<\|im_end\|>\r?$/) exit 1
        print request "<|im_end|>"
        next
    }
    { print }
    END { if (requests != 1) exit 1 }
' prompt.txt >pass-rate.prompt || fail "$seed" 'expected one request slot in the prompt'

if ! OPENBLAS_NUM_THREADS=1 on -p 8 llama-completion -m qwen2.5-0.5b-instruct-q4_k_m.gguf \
    -t 4 -ngl 0 -c 512 -n 128 --seed "$seed" --temp 0.2 --no-display-prompt -no-cnv \
    --grammar-file design.gbnf -f pass-rate.prompt </dev/null >pass-rate.draft 2>generation.log; then
    fail "$seed" 'draft generation did not complete'
fi
generation_ms=$(awk '/total time[[:space:]]*=/ {
    for (i=1; i<NF; ++i) if ($i == "=" && $(i+2) == "ms") print $(i+1)
}' generation.log)
[ -n "$generation_ms" ] || fail "$seed" 'missing draft generation time'

cp active.design previous.design
if ./avas-designer guest pass-rate.draft un_r138_01.profile active.design >checker.log 2>&1; then
    decision=accepted
    reason=
    active=activated
    grep -qx '# proposal_source=guest' active.design || fail "$seed" 'missing source marker'
    ../avas-vehicle 5000 >vehicle.log 2>&1 &
    vehicle=$!
    ../avas-guard >guard.log 2>&1 &
    guard=$!
    waitfor /dev/vehicle 8
    waitfor /dev/name/local/avas_guard 8
    ../avas-vehicle --replay pass-rate.cycle >writer.log 2>&1 &
    writer=$!
    ../avas-engine pass-rate.pcm 2 active.design un_r138_01.profile >engine.log 2>&1 ||
        fail "$seed" 'engine session did not complete'
    grep -q '^engine blocks=375 speed_milli_kmh=5000 ' engine.log ||
        fail "$seed" 'missing engine block count'
    grep -Eq '^guard pulses=375 worst_gap_ns=[0-9]+ sequence_errors=0$' guard.log ||
        fail "$seed" 'missing guard pulse count'
    [ "$(wc -c <pass-rate.pcm)" -eq 384000 ] || fail "$seed" 'unexpected capture size'
    engine='375 blocks'
else
    [ "$?" -eq 1 ] || fail "$seed" 'unexpected checker exit'
    decision=refused
    reason=$(sed -n 's/^proposal refused: //p' checker.log)
    [ -n "$reason" ] || fail "$seed" 'missing refusal reason'
    engine=skipped
    if [ -f active.design ] && cmp -s previous.design active.design; then
        active=unchanged
    else
        active=changed
        cp previous.design active.design
    fi
fi

printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t' \
    "$seed" "$request" "$decision" "$reason" "$active" "$engine" "$generation_ms"
awk '
    BEGIN { printf "\"" }
    {
        for (i=1; i<=length($0); ++i) {
            char = substr($0, i, 1)
            if (char == "\\" || char == "\"") printf "\\%s", char
            else if (char == "\t") printf "\\t"
            else if (char == "\r") printf "\\r"
            else printf "%s", char
        }
        printf "\\n"
    }
    END { print "\"" }
' pass-rate.draft
