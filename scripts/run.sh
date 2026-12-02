#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT=$PWD
if [[ $# -lt 1 || $# -gt 2 || ! $1 =~ ^[a-z0-9][a-z0-9-]*$ || ($# -eq 2 && $2 != --sound) ]]; then
    echo 'Usage: run.sh GUEST [--sound]' >&2
    exit 2
fi
vm=$1
remote=/tmp/qcv/run
info=$(bash "$ROOT/tools/qvm" info "$vm")
port=$(sed -n 's/.*port8080=\([0-9]*\).*/\1/p' <<<"$info")
[[ $port =~ ^[0-9]+$ ]] || { echo 'Boot the guest with a studio port forward first.' >&2; exit 1; }

programs=(build/x86_64/avas-{engine,guard,vehicle,studio})
for program in "${programs[@]}"; do
    if [[ ! -f $program ]]; then
        bash scripts/build.sh
        break
    fi
done

mode=file
if [[ ${2:-} == --sound ]]; then
    if readelf -d build/x86_64/avas-{engine,guard} |
        awk '/NEEDED.*\[libasound\.so([.][^]]+)?\]/ { count++ } END { exit count != 2 }'; then
        mode=sound
    else
        echo 'Sound output is not available yet. Using capture files.'
    fi
fi

if [[ $mode == sound ]]; then
    guest_dir=$(sed -n 's/^dir=//p' <<<"$info")
    if [[ -z $guest_dir ]] || ! grep -Fxq "sound=virtio-sound-pci -> $guest_dir/out.wav" <<<"$info"; then
        echo 'Boot the guest with bash tools/qvm up GUEST --sound to capture sound to a file.' >&2
        exit 1
    fi
    sound=/mnt/d/Projects/qnx-entries/_shared/sound
    (cd "$sound" && sha256sum -c SHA256SUMS)
fi
bash "$ROOT/tools/qvm" sudo "$vm" 'if [ -f /tmp/qcv/run/run-guest.sh ]; then sh /tmp/qcv/run/run-guest.sh stop; fi'
bash "$ROOT/tools/qvm" ssh "$vm" mkdir -p "$remote"
staging=$(bash "$ROOT/tools/qvm" ssh "$vm" mktemp -d "$remote/incoming.XXXXXX")
[[ $staging =~ ^/tmp/qcv/run/incoming\.[a-zA-Z0-9]+$ ]] || exit 1
trap 'bash "$ROOT/tools/qvm" ssh "$vm" "rm -f $staging/avas-engine $staging/avas-guard $staging/avas-vehicle $staging/avas-studio; rmdir $staging"' EXIT
bash "$ROOT/tools/qvm" put "$vm" "${programs[@]}" "$staging/"
bash "$ROOT/tools/qvm" ssh "$vm" "chmod 755 $staging/avas-* && mv -f $staging/avas-* $remote/ && rmdir $staging"
trap - EXIT
bash "$ROOT/tools/qvm" put "$vm" scripts/run-guest.sh src/studio/{index.html,studio.css,studio.js,glass.design,city.design} \
    profiles/*.profile "$remote/"
if [[ $mode == sound ]]; then
    bash "$ROOT/tools/qvm" put "$vm" "$sound/x86_64/sndrv-ctrl-virtio_snd.so" "$sound/io_snd_virtio.conf" /tmp/
    bash "$ROOT/tools/qvm" sudo "$vm" 'cp /tmp/sndrv-ctrl-virtio_snd.so /usr/lib/ && chmod 755 /usr/lib/sndrv-ctrl-virtio_snd.so'
    bash "$ROOT/tools/qvm" sudo "$vm" sh "$remote/run-guest.sh" load-sound
fi
bash "$ROOT/tools/qvm" sudo "$vm" sh "$remote/run-guest.sh" start "$mode"
printf 'Studio: http://127.0.0.1:%s\n' "$port"
