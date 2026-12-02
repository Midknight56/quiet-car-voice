#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
ROOT=$PWD
[[ $# == 1 && $1 =~ ^qcv-[a-z0-9-]+$ ]] || { echo 'Usage: t9.sh qcv-machine-name' >&2; exit 2; }
: "${QNX_TARGET:?source ~/qnx800/qnxsdp-env.sh first}"
vm=$1
shared=/mnt/d/Projects/qnx-entries/_shared/sound
mkdir -p build
take=$(mktemp -d "$PWD/build/t9.XXXXXX")
echo "T9 recording and logs: $take"
(cd "$shared" && sha256sum -c SHA256SUMS)
bash scripts/build.sh

owns_guest=0
stop_guest() {
    if (( owns_guest )); then
        bash "$ROOT/tools/qvm" down "$vm" || return 1
        owns_guest=0
    fi
}
guest_count() {
    bash "$ROOT/tools/qvm" list | awk '$2 == "active" { count++ } END { print count+0 }'
}
trap stop_guest EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
if bash "$ROOT/tools/qvm" list | awk -v name="$vm" '$1 == name && $2 == "active" { active=1 } END { exit !active }'; then
    echo "T9 needs a fresh guest. $vm is already active" >&2
    exit 1
fi
while ! reply=$(bash "$ROOT/tools/qvm" up "$vm" -- \
    -audiodev "wav,id=snd0,path=$take/out.wav,out.frequency=48000,out.channels=2,out.format=s16" \
    -device virtio-sound-pci,audiodev=snd0 2>&1); do
    case "$reply" in
        *'limit reached:'*|*' MB free '*|*'lock busy'*) echo "Waiting for a free machine ($(guest_count) active)"; sleep 60 ;;
        *'did not answer ssh'*|*'stopped while booting'*) owns_guest=1; echo 'Guest did not become ready'; exit 1 ;;
        *) printf '%s\n' "$reply" >&2; exit 1 ;;
    esac
done
owns_guest=1
bash scripts/deploy.sh "$vm" --sound
bash "$ROOT/tools/qvm" put "$vm" tests/target/t9-guest.sh tests/target/t4.design \
    profiles/un_r138_01.profile /tmp/qcv/
before=$(guest_count)
status=0
QVM_TIMEOUT=45 bash "$ROOT/tools/qvm" sudo "$vm" sh /tmp/qcv/t9-guest.sh | tee "$take/guest.txt" || status=$?
after=$(guest_count)
echo "T9 active guests before and after playback: $before and $after"
if (( status )); then
    echo "T9 RED: guest test command exited $status"
    QVM_TIMEOUT=5 bash "$ROOT/tools/qvm" ssh "$vm" 'tail -n 12 /tmp/qcv/t9-*.log' >"$take/diagnostics.txt" 2>&1 || :
fi
stop_guest
if (( status )); then exit "$status"; fi
python3 tests/target/t9-check.py "$take/out.wav"
