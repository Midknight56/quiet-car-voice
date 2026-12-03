#!/bin/bash
set -eo pipefail

mode=${1:-direct}
probe_dir=$(cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(cd "$probe_dir/../.." && pwd)
shared=/mnt/d/Projects/qnx-entries/_shared/sound
validators=/mnt/d/Projects/qnx-entries/qnx-virtio-snd
case "$mode" in
    direct) guest=quiet-car-voice-g6 ;;
    mix) guest=quiet-car-voice-g7 ;;
    *) echo "Usage: bash test.sh [direct|mix]" >&2; exit 2 ;;
esac

manifest=SHA256SUMS
[[ -f "$shared/$manifest" ]] || manifest=SHA256SUMS.txt
(cd "$shared" && sha256sum -c "$manifest")
take=$(mktemp -d "/tmp/qcv-$mode.XXXXXX")
echo "Recording and raw results: $take"
if [[ $mode == direct ]]; then
    source ~/qnx800/qnxsdp-env.sh >/dev/null
    qcc -Vgcc_ntox86_64 -std=c11 -Wall -Wextra -Werror -O2 \
        -o "$take/play-tone" "$probe_dir/play-tone.c" -lasound -lm
    inputs=("$take/play-tone")
else
    cp "$validators/tests/target/tone.py" "$take/"
    for hz in 440 660; do
        python3 "$take/tone.py" "$take/tone-$hz.wav" --rate 48000 --channels 2 \
            --format S16 --seconds 6 --frequency "$hz"
    done
    inputs=("$take/tone-440.wav" "$take/tone-660.wav")
fi
mkdir "$take/x86_64"
cp "$shared/x86_64/sndrv-ctrl-virtio_snd.so" "$take/x86_64/"
cp "$shared/io_snd_virtio.conf" "$shared/SOURCE-COMMIT.txt" "$shared/$manifest" "$take/"
(cd "$take" && tr -d '\r' < "$manifest" | awk '
    { file = $2; sub(/^\*/, "", file) }
    file == "x86_64/sndrv-ctrl-virtio_snd.so" || file == "io_snd_virtio.conf" { print; ++count }
    file == "SOURCE-COMMIT.txt" { print }
    END { if (count != 2) exit 1 }
' | sha256sum -c)
sed -nE 's/^(commit: )?([0-9a-f]{7,40})\r?$/Driver commit: \2/p' "$take/SOURCE-COMMIT.txt"

guest_count() {
    bash "$ROOT/tools/qvm" list | awk '$2 == "active" { count++ } END { print count+0 }'
}

owns_guest=0
stop_guest() {
    if (( owns_guest )); then
        bash "$ROOT/tools/qvm" down "$guest"
        bash "$ROOT/tools/qvm" list | awk -v name="$guest" '
            $1 == name { print $1, $2; stopped = ($2 == "inactive") }
            END { exit !stopped }
        '
        owns_guest=0
    fi
}
trap stop_guest EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
while ! boot=$(bash "$ROOT/tools/qvm" up "$guest" --cpus 2 -- \
    -audiodev "wav,id=snd0,path=$take/out.wav,out.frequency=48000,out.channels=2,out.format=s16" \
    -device virtio-sound-pci,audiodev=snd0 2>&1); do
    case "$boot" in
        *'limit reached:'*|*' MB free '*)
            echo "Waiting for a free slot ($(guest_count) active guests)"
            sleep 60 ;;
        *'did not answer ssh'*|*'stopped while booting'*)
            owns_guest=1
            echo 'Test guest did not become ready' >&2
            exit 1 ;;
        *) printf '%s\n' "$boot" >&2; exit 1 ;;
    esac
done
owns_guest=1
echo "Test guest ready"
bash "$ROOT/tools/qvm" put "$guest" "$take/x86_64/sndrv-ctrl-virtio_snd.so" "$take/io_snd_virtio.conf" "${inputs[@]}" /tmp
bash "$ROOT/tools/qvm" sudo "$guest" 'slay -f io-snd 2>/dev/null; cp /tmp/sndrv-ctrl-virtio_snd.so /usr/lib/ && chmod 755 /usr/lib/sndrv-ctrl-virtio_snd.so'
bash "$ROOT/tools/qvm" sudo "$guest" 'io-snd -c /tmp/io_snd_virtio.conf </dev/null >/tmp/vsnd-start.log 2>&1'
bash "$ROOT/tools/qvm" sudo "$guest" 'waitfor /dev/snd/controlC0 5'

before=$(guest_count)
playback_status=0
if [[ $mode == direct ]]; then
    QVM_TIMEOUT=35 bash "$ROOT/tools/qvm" ssh "$guest" 'chmod 755 /tmp/play-tone && /tmp/play-tone' \
        > "$take/direct.txt" || playback_status=$?
else
    QVM_TIMEOUT=35 bash "$ROOT/tools/qvm" ssh "$guest" '
        aplay -q --fatal-errors -D pcmPreferredp --period-size=768 --buffer-size=3072 /tmp/tone-440.wav & first=$!
        sleep 1
        aplay -q --fatal-errors -D pcmPreferredp --period-size=768 --buffer-size=3072 /tmp/tone-660.wav & second=$!
        wait "$first"; first_status=$?
        wait "$second"; second_status=$?
        echo "Player exits: 440 Hz $first_status, 660 Hz $second_status"
        [ "$first_status" -eq 0 ] && [ "$second_status" -eq 0 ]
    ' > "$take/mix.txt" || playback_status=$?
fi
after=$(guest_count)
echo "Active guests before/after playback: $before/$after"
with_guest_counts() {
    sed "/ ms/s/$/ (active guests before\/after playback: $before\/$after)/" "$@"
}
with_guest_counts "$take/$mode.txt"
stop_guest
if (( playback_status )); then
    echo "Playback exit: $playback_status" >&2
    exit "$playback_status"
fi

if [[ $mode == direct ]]; then
    grep -q '^Played 440 Hz: 288000 frames, 1125 blocks' "$take/direct.txt"
    grep -q '^Write calls: 1125,' "$take/direct.txt"
    cp "$validators/tests/target/wavcheck.py" "$take/"
    python3 "$take/wavcheck.py" "$take/out.wav" --rate 48000 --channels 2 --format S16 \
        --frequency 440 --rms-min 0.255 --rms-max 0.263 --frames 288000 --max-short 960 --silence-ms 1 \
        | with_guest_counts
else
    cp "$validators/tools/check-mix.py" "$take/"
    python3 "$probe_dir/../4-C2/check-tones.py" "$take/check-mix.py" "$take/out.wav" | with_guest_counts
fi
