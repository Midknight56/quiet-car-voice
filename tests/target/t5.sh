#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
[[ $# == 1 ]] || { echo 'Usage: t5.sh MACHINE' >&2; exit 2; }
: "${QNX_TARGET:?source ~/qnx800/qnxsdp-env.sh first}"
mkdir -p build/t5
qcc -Vgcc_ntox86_64 -std=gnu11 -Wall -Wextra -Werror -O2 -Iinclude -Isrc/dsp \
    tests/target/t5-probe.c -o build/t5/t5-probe
qvm put "$1" build/t5/t5-probe tests/target/t5-guest.sh /tmp/qcv/
qvm sudo "$1" sh /tmp/qcv/t5-guest.sh
