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
    tests/target/t8-invalid.draft /tmp/qcv/t8/
qvm sudo "$vm" sh /tmp/qcv/t8/t8-guest.sh "${T8_SMOKE:-0}"
