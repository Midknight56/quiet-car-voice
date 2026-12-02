#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
ROOT=$PWD
[[ $# == 1 ]] || { echo 'Usage: t4.sh MACHINE' >&2; exit 2; }
: "${QNX_TARGET:?source ~/qnx800/qnxsdp-env.sh first}"
vm=$1
probe=$(mktemp -d)
trap 'rm -r -- "$probe"' EXIT
qcc -Vgcc_ntox86_64 -std=gnu11 -Wall -Wextra -Werror -O2 -Iinclude -Isrc/dsp -Isrc/engine \
    tests/target/t4-probe.c src/engine/sink.c src/dsp/*.c -lm -o "$probe/t4-probe"
bash "$ROOT/tools/qvm" put "$vm" "$probe/t4-probe" tests/target/t4-guest.sh tests/target/t4.design /tmp/qcv/
bash "$ROOT/tools/qvm" ssh "$vm" mkdir -p /tmp/qcv/profiles
bash "$ROOT/tools/qvm" put "$vm" profiles/un_r138_01.profile profiles/us_fmvss_141.profile /tmp/qcv/profiles/
bash "$ROOT/tools/qvm" sudo "$vm" sh /tmp/qcv/t4-guest.sh
