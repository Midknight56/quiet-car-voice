#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
vm=${1:?usage: deploy.sh MACHINE [--sound]}
if [[ $# -gt 2 || ( $# == 2 && $2 != --sound ) ]]; then
    echo 'Usage: deploy.sh MACHINE [--sound]' >&2
    exit 2
fi
names=(avas-engine avas-guard avas-vehicle avas-meter avas-studio)
files=()
for name in "${names[@]}"; do files+=("build/x86_64/$name"); done
qvm ssh "$vm" mkdir -p /tmp/qcv
qvm put "$vm" "${files[@]}" /tmp/qcv/
qvm ssh "$vm" 'chmod 755 /tmp/qcv/avas-*'
if [[ $# == 2 ]]; then
    shared=/mnt/d/Projects/qnx-entries/_shared/sound
    qvm put "$vm" "$shared/x86_64/sndrv-ctrl-virtio_snd.so" "$shared/io_snd_virtio.conf" /tmp
    qvm sudo "$vm" 'slay -f io-snd 2>/dev/null; cp /tmp/sndrv-ctrl-virtio_snd.so /usr/lib/ && chmod 755 /usr/lib/sndrv-ctrl-virtio_snd.so'
    qvm sudo "$vm" 'io-snd -c /tmp/io_snd_virtio.conf </dev/null >/tmp/vsnd-start.log 2>&1'
    qvm sudo "$vm" 'waitfor /dev/snd/controlC0 5'
fi
