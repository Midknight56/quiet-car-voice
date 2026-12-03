#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
ROOT=$PWD
[[ $# == 1 ]] || { echo 'Usage: t7.sh MACHINE' >&2; exit 2; }
: "${QNX_TARGET:?source ~/qnx800/qnxsdp-env.sh first}"
if [[ ! -f src/studio/build.sh ]]; then
    echo 'T7 RED: studio service and page are missing'
    exit 1
fi
vm=$1
scratch=$(mktemp -d)
trap 'rm -r -- "$scratch"' EXIT
bash src/studio/build.sh
bash "$ROOT/tools/qvm" ssh "$vm" mkdir -p /tmp/qcv/studio
bash "$ROOT/tools/qvm" put "$vm" build/x86_64/avas-studio src/studio/index.html src/studio/studio.css \
    src/studio/studio.js src/studio/*.design profiles/*.profile tests/target/t7-guest.sh \
    /tmp/qcv/studio/
bash "$ROOT/tools/qvm" sudo "$vm" sh /tmp/qcv/studio/t7-guest.sh start
trap 'bash "$ROOT/tools/qvm" sudo "$vm" sh /tmp/qcv/studio/t7-guest.sh stop; rm -r -- "$scratch"' EXIT
port=$(bash "$ROOT/tools/qvm" info "$vm" | sed -n 's/.*port8080=\([0-9]*\).*/\1/p')
[[ "$port" =~ ^[0-9]+$ ]]
base=http://127.0.0.1:$port
echo "T7 guest forward: qvm info $vm port8080, $base -> guest port 8080"
curl --noproxy '*' --fail --silent --retry 10 --retry-connrefused "$base/" >/dev/null
available=$(awk '/MemAvailable/{print $2}' /proc/meminfo)
(( available >= 8388608 )) || { echo 'T7 RED: browser needs 8 GiB available'; exit 1; }
echo "T7 browser memory available: ${available} KiB"
if [[ -z ${T7_BROWSER:-} ]]; then bash scripts/fetch-browser.sh || { echo "T7 RED: no headless browser; run bash scripts/fetch-browser.sh or set T7_BROWSER"; exit 1; }; fi
browser=${T7_BROWSER:-"$HOME/.cache/qnx-browser/chrome-headless-shell-linux64/chrome-headless-shell"}
python3 tests/target/t7-browser.py "$browser" "$base" "$scratch" "$vm"
