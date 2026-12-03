#!/bin/bash

qcv_sound_files() {
    # QCV_SOUND_DIR wins; then the pinned build from scripts/fetch-sound-driver.sh; then a sibling checkout.
    local dir=${QCV_SOUND_DIR:-}
    if [[ -z $dir ]]; then
        if [[ -f build/sound/build/x86_64/sndrv-ctrl-virtio_snd.so ]]; then dir=build/sound/build
        elif [[ -f ../qnx-virtio-snd/build/x86_64/sndrv-ctrl-virtio_snd.so ]]; then dir=../qnx-virtio-snd/build
        else bash scripts/fetch-sound-driver.sh >&2 || return 1; dir=build/sound/build
        fi
    fi
    local binaries=$dir
    if [[ -d $dir/x86_64 ]]; then binaries=$dir/x86_64; fi
    # A sibling build keeps its config in the project's conf folder, next to build.
    local conf=$dir/io_snd_virtio.conf
    if [[ ! -f $conf && -f $dir/../conf/io_snd_virtio.conf ]]; then conf=$dir/../conf/io_snd_virtio.conf; fi
    sound_files=("$binaries/sndrv-ctrl-virtio_snd.so" "$binaries/vsnd-info" "$conf")
    local file
    for file in "${sound_files[@]}"; do
        if [[ ! -f $file || ! -r $file ]]; then
            printf 'Set QCV_SOUND_DIR to the sound driver build folder. Missing or unreadable file: %s\n' "$file" >&2
            return 1
        fi
    done
    if [[ -f $dir/SHA256SUMS ]]; then
        (cd "$dir" && sha256sum --quiet -c SHA256SUMS)
    fi
}

# The test and studio runner share the same sound file lookup.
if [[ ${BASH_SOURCE[0]} != "$0" ]]; then return 0; fi
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT=$PWD
vm=${1:?usage: deploy.sh MACHINE [--sound]}
if [[ $# -gt 2 || ( $# == 2 && $2 != --sound ) ]]; then
    echo 'Usage: deploy.sh MACHINE [--sound]' >&2
    exit 2
fi
if [[ $# == 2 ]]; then qcv_sound_files; fi
names=(avas-engine avas-guard avas-vehicle avas-meter avas-studio)
files=()
for name in "${names[@]}"; do files+=("build/x86_64/$name"); done
bash "$ROOT/tools/qvm" ssh "$vm" mkdir -p /tmp/qcv
bash "$ROOT/tools/qvm" put "$vm" "${files[@]}" /tmp/qcv/
bash "$ROOT/tools/qvm" ssh "$vm" 'chmod 755 /tmp/qcv/avas-*'
if [[ $# == 2 ]]; then
    bash "$ROOT/tools/qvm" put "$vm" "${sound_files[@]}" /tmp/
    bash "$ROOT/tools/qvm" sudo "$vm" 'slay -f io-snd 2>/dev/null; cp /tmp/sndrv-ctrl-virtio_snd.so /usr/lib/ && chmod 755 /usr/lib/sndrv-ctrl-virtio_snd.so'
    bash "$ROOT/tools/qvm" sudo "$vm" 'io-snd -c /tmp/io_snd_virtio.conf </dev/null >/tmp/vsnd-start.log 2>&1'
    bash "$ROOT/tools/qvm" sudo "$vm" 'waitfor /dev/snd/controlC0 5'
fi
