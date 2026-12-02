#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
[[ $# == 1 ]] || { echo 'Usage: t3.sh MACHINE' >&2; exit 2; }
: "${QNX_TARGET:?source ~/qnx800/qnxsdp-env.sh first}"
vm=$1
probe=$(mktemp -d)
trap 'rm -r -- "$probe"' EXIT
qcc -Vgcc_ntox86_64 -std=gnu11 -Wall -Wextra -Werror -O2 -Iinclude \
    tests/target/t3-probe.c -o "$probe/t3-probe"
qvm put "$vm" "$probe/t3-probe" tests/target/t3-guest.sh cycles/smoke.txt /tmp/qcv/
qvm sudo "$vm" sh /tmp/qcv/t3-guest.sh
