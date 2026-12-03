#!/bin/bash
# One command demo: build, boot a fresh guest with the sound device, start the vehicle signals, guard, engine and
# studio, print the studio address, and stop everything on Ctrl+C.
# Usage: bash scripts/demo.sh [GUEST]   (needs QVM_IMG and the QNX kit environment; see BUILD.md)
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT=$PWD
vm=${1:-quiet-car-voice-demo}
[[ $vm =~ ^[a-z0-9][a-z0-9-]*$ ]] || { echo 'Usage: demo.sh [GUEST]' >&2; exit 2; }
: "${QNX_TARGET:?source ~/qnx800/qnxsdp-env.sh first}"
bash scripts/build.sh
bash scripts/fetch-sound-driver.sh >/dev/null 2>&1 || [[ -n ${QCV_SOUND_DIR:-} || -f ../qnx-virtio-snd/build/x86_64/sndrv-ctrl-virtio_snd.so ]]
stopped=0
finish() {
    (( stopped )) && return; stopped=1
    echo; echo 'Stopping the services and the guest.'
    bash "$ROOT/tools/qvm" sudo "$vm" 'sh /tmp/qcv/run/run-guest.sh stop' >/dev/null 2>&1 || :
    bash "$ROOT/tools/qvm" down "$vm" >/dev/null 2>&1 || :
    echo 'Stopped.'
}
trap finish EXIT
trap 'exit 130' INT TERM
bash "$ROOT/tools/qvm" up "$vm" --sound
bash scripts/run.sh "$vm" --sound
echo "Guest $vm is running the vehicle signals, guard, engine and studio."
echo 'Open the studio address above in a browser. The engine sound is written to the guest sound device.'
echo 'Press Ctrl+C to stop.'
if [[ -n ${DEMO_SECONDS:-} ]]; then sleep "$DEMO_SECONDS"; else while :; do sleep 3600; done; fi
