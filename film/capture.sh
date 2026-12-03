#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
machine=${1:?Provide a fresh machine named quiet-car-voice-gN}
out=${2:?Provide a new take folder outside the repository}
[[ $machine =~ ^quiet-car-voice-g[0-9]+$ ]]
out=$(realpath -m "$out")
[[ "$out/" != "$root/"* && ! -e $out ]]
mkdir -p "$out"

for program in asciinema ffmpeg ffprobe tesseract sshpass; do command -v "$program" >/dev/null; done
python3 -B -c 'import PIL, pexpect, pyte'
: "${QNX_TARGET:?Load the build environment first}"
source scripts/deploy.sh
qcv_sound_files

qvm() { bash "$root/tools/qvm" "$@"; }
active() { qvm list | awk -v name="$machine" '$1 == name && $2 == "active" {print $1}'; }
if [[ -n $(active) ]]; then
    echo 'Choose a fresh machine name.' >&2
    exit 1
fi

scratch=$(mktemp -d)
owned=0
finish() {
    if (( owned )); then qvm down "$machine"; fi
    rm -f -- "$scratch/stop-engine"
    rmdir -- "$scratch"
}
trap finish EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

bash scripts/build.sh
qcc -Vgcc_ntox86_64 -Wall -Wextra -Werror -O2 \
    codelab/a-real-time-sound-engine-on-qnx-with-a-guard-that-takes-over/stop-engine.c \
    -o "$scratch/stop-engine"

while ! reply=$(qvm up "$machine" -- \
    -audiodev "wav,id=snd0,path=$out/device.wav,out.frequency=48000,out.channels=2,out.format=s16" \
    -device virtio-sound-pci,audiodev=snd0 2>&1); do
    case "$reply" in
        *'limit reached:'*|*' MB free '*|*'lock busy'*)
            echo 'Waiting 60 seconds for a guest slot.'
            sleep 60 ;;
        *'already up'*) echo 'Choose a fresh machine name.' >&2; exit 1 ;;
        *) owned=1; echo 'Guest did not become ready. See the private boot log.' >&2
           printf '%s\n' "$reply" >"$out/boot.txt"; exit 1 ;;
    esac
done
owned=1
bash scripts/deploy.sh "$machine" --sound
qvm ssh "$machine" mkdir -p /tmp/qcv/run
qvm put "$machine" scripts/run-guest.sh film/film-guest.sh "$scratch/stop-engine" \
    src/studio/{index.html,studio.css,studio.js,glass.design,city.design} profiles/*.profile /tmp/qcv/run/
qvm ssh "$machine" 'cp /tmp/qcv/avas-* /tmp/qcv/run/ && chmod 755 /tmp/qcv/run/avas-* /tmp/qcv/run/stop-engine'
qvm sudo "$machine" hostname quietcar
python3 -B film/capture.py "$machine" "$out"
qvm down "$machine"
[[ -z $(active) ]]
owned=0
echo 'Capture saved. Guest is inactive.'
