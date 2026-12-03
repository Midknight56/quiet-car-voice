#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
machine=${1:?Provide a fresh guest name}
out=$(realpath -m "${2:?Provide a new take folder}")
[[ $machine =~ ^quiet-car-voice-g2[0-9]$ ]]
[[ "$out/" != "$root/"* && ! -e $out ]]
: "${QNX_TARGET:?Load the build environment first}"
for program in asciinema sshpass; do command -v "$program" >/dev/null; done
python3 -B -c 'import pexpect'
source scripts/deploy.sh
qcv_sound_files
mkdir -p "$out"

qvm() { bash "$root/tools/qvm" "$@"; }
active() { qvm list | awk -v name="$machine" '$1 == name && $2 == "active" {print $1}'; }
[[ -z $(active) ]] || { echo 'Choose a fresh guest name.' >&2; exit 1; }

scratch=$(mktemp -d)
owned=0
finish() {
    if (( owned )); then qvm down "$machine"; fi
    rm -f -- "$scratch"/{avas-engine,avas-guard,avas-vehicle,avas-designer} \
        "$scratch/scripts/fetch-model.sh" "$scratch/build/model"
    rmdir -- "$scratch/scripts" "$scratch/build" "$scratch"
}
trap finish EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
mkdir -p "$scratch"/{scripts,build}
cache=$(realpath -m "${QCV_FILM_MODEL_CACHE:-$(dirname "$out")/model}")
[[ "$cache/" != "$root/"* ]]
mkdir -p "$cache"
ln -s -- "$cache" "$scratch/build/model"
cp scripts/fetch-model.sh "$scratch/scripts/"
bash "$scratch/scripts/fetch-model.sh" >"$out/model.txt" 2>&1
models=("$cache/"*.gguf)
[[ ${#models[@]} == 1 && -f ${models[0]} ]]

cc=(qcc -Vgcc_ntox86_64 -std=gnu11 -D_QNX_SOURCE -Wall -Wextra -Werror -O2 -Iinclude -Isrc/dsp)
"${cc[@]}" -DAVAS_ENABLE_SOUND src/engine/*.c src/dsp/*.c -lasound -lm -o "$scratch/avas-engine"
"${cc[@]}" -DAVAS_ENABLE_SOUND src/guard/*.c src/engine/sound_sink.c -lasound -o "$scratch/avas-guard"
"${cc[@]}" src/vehicle/main.c -o "$scratch/avas-vehicle"
bash src/ai-designer/build.sh qnx "$scratch/avas-designer"

while ! qvm up "$machine" --mem 4G --cpus 4 -- \
    -audiodev "wav,id=snd0,path=$out/device.wav,out.frequency=48000,out.channels=2,out.format=s16" \
    -device virtio-sound-pci,audiodev=snd0 >"$out/boot.txt" 2>&1; do
    case $(<"$out/boot.txt") in
        *'limit reached:'*|*' MB free '*|*'lock busy'*)
            echo 'Waiting 60 seconds for a guest slot.'
            sleep 60 ;;
        *'already up'*) echo 'Choose a fresh guest name.' >&2; exit 1 ;;
        *) owned=1; echo 'See the private boot log.' >&2; exit 1 ;;
    esac
done
owned=1

qvm ssh "$machine" mkdir -p /tmp/qcv/run
qvm put "$machine" "$scratch"/avas-* film/words-guest.sh scripts/run-guest.sh \
    profiles/un_r138_01.profile probes/4-C4/{prompt.txt,design.gbnf} /tmp/qcv/run/
qvm put "$machine" "${models[0]}" /tmp/qcv/run/model.gguf
qvm put "$machine" "${sound_files[@]}" /tmp/
qvm sudo "$machine" 'cp /tmp/sndrv-ctrl-virtio_snd.so /usr/lib/ && chmod 755 /usr/lib/sndrv-ctrl-virtio_snd.so'
qvm sudo "$machine" 'sh /tmp/qcv/run/run-guest.sh load-sound'
if ! qvm ssh "$machine" command -v llama-completion >/dev/null; then
    qvm sudo "$machine" apk add llama.cpp llama.cpp-extras >"$out/packages.txt" 2>&1
fi
qvm ssh "$machine" 'chmod 755 /tmp/qcv/run/avas-*'
if ! python3 -B film/words_capture.py "$machine" "$out"; then
    for log in generation vehicle drive guard engine; do
        qvm get "$machine" "/tmp/qcv/run/$log.log" "$out/" 2>/dev/null || :
    done
    exit 1
fi
qvm get "$machine" /tmp/qcv/run/draft.txt "$out/"
qvm down "$machine"
[[ -z $(active) ]]
owned=0
echo 'Words scene saved. Guest is inactive.'
