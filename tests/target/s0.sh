#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
ROOT=$PWD
running=0
if [[ ${1:-} == --running ]]; then
    running=1
    shift
fi
[[ $# -le 1 && ( $running == 0 || $# == 1 ) ]] || { echo 'Usage: s0.sh [--running] [MACHINE]'; exit 2; }
vm=${1:-qcv-gate}
[[ $vm =~ ^qcv-[a-z0-9-]+$ ]] || { echo 'Expected a neutral qcv machine name'; exit 2; }
if (( ! running )); then
    for name in engine guard vehicle meter studio; do
        test -x "build/x86_64/avas-$name" || { echo "S0 RED: missing avas-$name"; exit 1; }
    done
    while true; do
        if reply=$(bash "$ROOT/tools/qvm" up "$vm" 2>&1); then break; fi
        case "$reply" in
            *"limit reached:"*) echo 'Waiting for a free machine' >&2; sleep 60 ;;
            *"did not answer ssh"*|*"stopped while booting"*) bash "$ROOT/tools/qvm" down "$vm"; echo 'Machine did not become ready'; exit 1 ;;
            *) echo "$reply" >&2; exit 1 ;;
        esac
    done
    trap 'bash "$ROOT/tools/qvm" down "$vm"' EXIT
    trap 'exit 130' INT TERM
    echo "fresh guest=$vm"
    bash scripts/deploy.sh "$vm"
fi
bash "$ROOT/tools/qvm" put "$vm" tests/target/s0-guest.sh /tmp/qcv/
output=$(bash "$ROOT/tools/qvm" sudo "$vm" sh /tmp/qcv/s0-guest.sh) || { echo "$output"; exit 1; }
printf '%s\n' "$output"
# Count from the independent guard. Compare with five seconds at 48 kHz / 256.
awk '
/^engine blocks=/ {split($2,b,"="); split($3,s,"="); split($4,t,"="); engine++; blocks=b[2]; speed=s[2]; elapsed=t[2]}
/^guard pulses=/ {split($2,p,"="); split($3,g,"="); split($4,e,"="); guard++; pulses=p[2]; gap=g[2]; errors=e[2]}
/^bytes=/ {split($0,n,"="); files++; bytes=n[2]}
END {
  ok=(engine==1 && guard==1 && files==1 && speed==13750 && elapsed>=5000000000 && elapsed<5500000000 &&
      pulses>=919 && pulses<=956 && blocks==pulses && gap>0 && errors=="0" && bytes==blocks*1024)
  print ok ? "S0 PASS" : "S0 RED"
  exit !ok
}' <<< "$output"
