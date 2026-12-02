#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
ROOT=$PWD
[[ $# == 1 ]] || { echo 'Usage: t10.sh MACHINE' >&2; exit 2; }
vm=$1
[[ -f scripts/run.sh ]] || { echo 'T10 RED: scripts/run.sh is missing'; exit 1; }
run=$(bash scripts/run.sh "$vm")
printf '%s\n' "$run"
base=$(sed -n 's/^Studio: //p' <<<"$run")
scratch=$(mktemp)
guest() { bash "$ROOT/tools/qvm" sudo "$vm" sh /tmp/qcv/run/run-guest.sh "$@"; }
cleanup() {
    local result=$?
    if [[ -s $scratch ]]; then approve "$scratch" >/dev/null || result=1; fi
    guest stop || result=1
    rm -f -- "$scratch"
    exit "$result"
}
trap cleanup EXIT
trap 'exit 130' INT TERM
request() { curl --noproxy '*' --fail --silent --show-error --max-time 5 "$@"; }
approve() {
    [[ $(request -H "Origin: $base" --data-binary "@$1" "$base/design") == 'Design saved for the engine' ]]
}
read_market() { request "$base/sheet.csv" | awk -F, '$1 == "Market speed limit km/h" {print $2}'; }
request "$base/approved" >"$scratch"
approve presets/un.design
[[ $(read_market) == 20 ]]
guest restart-engine
bash "$ROOT/tools/qvm" put "$vm" tests/target/t10-guest.sh /tmp/qcv/run/
probe() { bash "$ROOT/tools/qvm" sudo "$vm" sh /tmp/qcv/run/t10-guest.sh "$@"; }
bash "$ROOT/tools/qvm" list | awk '$2 == "active" {count++} END {print "T10 active guests:", count+0}'
probe running
sed 's/$/\r/' presets/us.design | approve -
[[ $(read_market) == 30 ]]
probe stopped 25000 quiet
probe follow 20000 sound
guest restart-engine
probe stopped 31000 quiet
probe follow 25000 sound
guest restart-engine
probe stopped 25000 sound
echo 'T10 PASS: the guard follows each engine session after the studio changes market'
