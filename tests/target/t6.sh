#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
ROOT=$PWD
[[ $# == 1 ]] || { echo 'Usage: t6.sh MACHINE' >&2; exit 2; }
vm=$1
for name in un us; do
    [[ -r presets/$name.design ]] || { echo "T6 RED: missing presets/$name.design"; exit 1; }
done
bash "$ROOT/tools/qvm" ssh "$vm" mkdir -p /tmp/qcv/t6
bash "$ROOT/tools/qvm" put "$vm" tests/target/t6-guest.sh presets/{un,us}.design profiles/*.profile /tmp/qcv/t6/
cleanup() {
    local result=$?
    if ! bash "$ROOT/tools/qvm" sudo "$vm" sh /tmp/qcv/t6/t6-guest.sh stop >/dev/null; then
        echo 'T6 RED: could not stop test services' >&2
        result=1
    fi
    exit "$result"
}
trap cleanup EXIT
trap 'exit 130' INT TERM
bash "$ROOT/tools/qvm" sudo "$vm" sh /tmp/qcv/t6/t6-guest.sh start
port=$(bash "$ROOT/tools/qvm" info "$vm" | sed -n 's/.*port8080=\([0-9]*\).*/\1/p')
[[ "$port" =~ ^[0-9]+$ ]] || { echo 'T6 RED: missing studio port'; exit 1; }
python3 tests/target/t6-check.py "$vm" "$port"
