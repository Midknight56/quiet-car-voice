#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
ROOT=$PWD
[[ $# == 1 || ( $# == 2 && $2 == band ) ]] || { echo 'Usage: t5.sh MACHINE [band]' >&2; exit 2; }
: "${QNX_TARGET:?source ~/qnx800/qnxsdp-env.sh first}"
mkdir -p build/t5
qcc -Vgcc_ntox86_64 -std=gnu11 -Wall -Wextra -Werror -O2 -Iinclude -Isrc/dsp \
    tests/target/t5-probe.c -o build/t5/t5-probe
bash "$ROOT/tools/qvm" put "$1" build/t5/t5-probe tests/target/t5-guest.sh profiles/un_r138_01.profile /tmp/qcv/
log=$(mktemp build/t5/run.XXXXXX)
trap 'rm -f "$log"' EXIT
active_guests() {
    bash "$ROOT/tools/qvm" list | awk '$2 == "active" { ++count } END { print count + 0 }'
}
run_case() {
    local status=0 before after
    before=$(active_guests) || return 1
    bash "$ROOT/tools/qvm" sudo "$1" sh /tmp/qcv/t5-guest.sh "$2" >"$log" 2>&1 || status=$?
    after=$(active_guests) || return 1
    awk -v before="$before" -v after="$after" '
        /ns|^T5 RED/ { printf "[active guests at start=%s end=%s] ", before, after }
        { print }
    ' "$log"
    return "$status"
}
status=0
if [[ $# == 1 ]]; then run_case "$1" base || status=$?; fi
run_case "$1" band || status=$?
exit "$status"
