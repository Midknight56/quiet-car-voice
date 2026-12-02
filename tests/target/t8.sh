#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
[[ $# == 1 ]] || { echo 'Usage: t8.sh MACHINE' >&2; exit 2; }
: "${QNX_TARGET:?source ~/qnx800/qnxsdp-env.sh first}"
vm=$1
model=/mnt/d/Projects/qnx-entries/_data/quiet-car-voice/4-C4-work/qwen2.5-0.5b-instruct-q4_k_m.gguf
out=build/t8
mkdir -p "$out"
bash src/ai-designer/build.sh qnx "$out/avas-designer"
qcc -Vgcc_ntox86_64 -std=c11 -Wall -Wextra -Werror -O2 tests/target/t8-cpu.c -o "$out/t8-cpu"
qvm ssh "$vm" 'mkdir -p /tmp/qcv/t8'
if ! qvm ssh "$vm" 'command -v llama-completion && command -v llama-bench' >/dev/null; then
    qvm sudo "$vm" apk add llama.cpp llama.cpp-extras >"$out/packages.log" 2>&1
fi
if ! qvm ssh "$vm" "test -f /tmp/qcv/t8/${model##*/} && test \$(wc -c </tmp/qcv/t8/${model##*/}) -eq 491400032"; then
    qvm put "$vm" "$model" /tmp/qcv/t8/
fi
qvm put "$vm" "$out/avas-designer" "$out/t8-cpu" probes/4-C4/design.gbnf probes/4-C4/prompt.txt \
    profiles/un_r138_01.profile tests/target/t8-guest.sh tests/target/t8-valid.draft \
    tests/target/t8-invalid.draft tests/target/t8-start.sh /tmp/qcv/t8/
smoke=${T8_SMOKE:-0}
qvm sudo "$vm" sh /tmp/qcv/t8/t8-start.sh "$smoke"
interval=45
if [[ $smoke == 1 ]]; then interval=2; fi
seen=0 lost=0
while true; do
    if snapshot=$(timeout 15s qvm ssh "$vm" 'cd /tmp/qcv/t8 &&
        code=; if [ -f t8-run.status ]; then code=$(cat t8-run.status); fi
        cat t8-run.log || exit 1
        if [ -n "$code" ]; then printf "T8 remote exit=%s\n" "$code"; fi'); then
        lost=0
        mapfile -t lines < <(printf '%s' "$snapshot")
        for ((i=seen; i<${#lines[@]}; ++i)); do
            printf '%s\n' "${lines[i]}"
            if [[ ${lines[i]} =~ ^T8\ remote\ exit=([0-9]+)$ ]]; then exit "${BASH_REMATCH[1]}"; fi
        done
        seen=${#lines[@]}
    elif (( ++lost == 4 )); then
        echo 'T8 RED: four consecutive result fetches failed' >&2
        exit 1
    fi
    sleep "$interval"
done
