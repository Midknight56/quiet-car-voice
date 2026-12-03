#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
ROOT=$PWD
fresh=0
if [[ ${1:-} == --fresh ]]; then fresh=1; shift; fi
seconds=1800
mode=audible
case ${1:-} in
    --smoke) mode=1; shift ;;
    --audible-smoke) seconds=2; shift ;;
esac
setup=${T8_SETUP:-A}
[[ $# == 1 && $1 =~ ^[a-z0-9][a-z0-9-]*$ && $setup =~ ^[ABC]$ ]] || {
    echo 'Usage: t8.sh [--fresh] [--smoke|--audible-smoke] MACHINE' >&2; exit 2;
}
: "${QNX_TARGET:?source ~/qnx800/qnxsdp-env.sh first}"
vm=$1
record=0
if [[ $mode == audible && ${T8_PREPARE_ONLY:-0} != 1 ]]; then
    if (( ! fresh )) || [[ $setup != A ]]; then
        echo 'T8 recording needs a fresh guest with setup A' >&2
        exit 2
    fi
    record=1
fi
model_name=qwen2.5-0.5b-instruct-q4_k_m.gguf
model=${QCV_MODEL:-build/model/$model_name}
if [[ $model != /* ]]; then model=$ROOT/$model; fi
need_model() {
    # A fresh clone has no model yet: fetch the pinned file (size and SHA256 checked) unless the caller chose one.
    if [[ -z ${QCV_MODEL:-} && ! -f $model ]]; then
        echo 'T8 model not found. Fetching the pinned model file (491,400,032 bytes) once'
        bash "$ROOT/scripts/fetch-model.sh" || {
            echo 'Model fetch failed. Run bash scripts/fetch-model.sh, or set QCV_MODEL to a model file.' >&2
            return 1
        }
    fi
    if [[ ! -f $model || ! -r $model ]]; then
        printf 'Model is missing or unreadable: %s. Run bash scripts/fetch-model.sh or set QCV_MODEL.\n' "$model" >&2
        return 1
    fi
}
if (( fresh )) || [[ -n ${QCV_MODEL:-} ]]; then need_model; fi
out=build/t8
mkdir -p "$out"
bash src/ai-designer/build.sh qnx "$out/avas-designer"
qcc -Vgcc_ntox86_64 -std=c11 -Wall -Wextra -Werror -O2 tests/target/t8-ab-cpu.c -o "$out/t8-ab-cpu"
qcc -Vgcc_ntox86_64 -std=c11 -Wall -Wextra -Werror -O2 tests/target/t8-memload.c -o "$out/t8-memload"

owns_guest=0
collect_logs=0
audio_module=
recorder=
own_server=0
guest_count() {
    bash "$ROOT/tools/qvm" list | awk '$2 == "active" { count++ } END { print count+0 }'
}
save_guest_logs() {
    local file partial
    for file in guard.log guard-errors.log engine.log engine-errors.log late.blocks; do
        partial=$take/$file.partial
        if timeout 5s bash "$ROOT/tools/qvm" ssh "$vm" "cat /tmp/qcv/t8/$file" \
            >"$partial" 2>>"$take/evidence-fetch.log" && mv "$partial" "$take/$file"; then
            continue
        fi
        if [[ ! -s $partial ]]; then rm -f "$partial"; fi
        printf 'T8 could not save %s\n' "$file" >&2
    done
}
stop_guest() {
    if (( owns_guest )); then
        local guests
        if (( collect_logs )); then
            collect_logs=0
            save_guest_logs
        fi
        bash "$ROOT/tools/qvm" down "$vm" >/dev/null || return 1
        guests=$(bash "$ROOT/tools/qvm" list) || return 1
        if awk -v name="$vm" '$1 == name && $2 == "active" { active=1 } END { exit !active }' <<<"$guests"; then
            echo 'T8 guest is still active' >&2
            return 1
        fi
        owns_guest=0
    fi
}
stop_recording() {
    local status=0
    if [[ -n $recorder ]]; then
        kill -TERM "$recorder" 2>/dev/null || status=1
        wait "$recorder" || status=1
        recorder=
    fi
    if [[ -n $audio_module ]]; then
        pactl unload-module "$audio_module" || return 1
        audio_module=
    fi
    if (( own_server )); then
        # Stop the private server T8 started, so no sound server outlives the test.
        kill "$(cat "${QCV_AUDIO_HOME:-$HOME/.cache/qcv-audio}/run/pulse/pid")" 2>/dev/null || true
        own_server=0
    fi
    return "$status"
}
cleanup() {
    local status=0
    stop_guest || status=1
    stop_recording || status=1
    if (( status )); then exit "$status"; fi
}
if (( fresh )); then
    boot_options=()
    deploy_options=()
    if [[ $setup == B ]]; then boot_options=(-- -append '-c model:0xe -- --'); fi
    guests=$(bash "$ROOT/tools/qvm" list)
    if awk -v name="$vm" '$1 == name && $2 == "active" { active=1 } END { exit !active }' <<<"$guests"; then
        echo "T8 needs a fresh guest. $vm is already active" >&2
        exit 1
    fi
    trap cleanup EXIT
    trap 'exit 130' INT
    trap 'exit 143' TERM
    if (( record )); then
        source scripts/deploy.sh
        qcv_sound_files
        take=$(mktemp -d "$ROOT/$out/audible.XXXXXX")
        # Use the session's sound server if it answers; otherwise start the private one in the user's cache.
        if ! LC_ALL=C pactl info >/dev/null 2>&1; then
            PULSE_SERVER=$(bash tools/local-sound-server.sh) || { echo 'T8 could not start a local sound server' >&2; exit 1; }
            own_server=1
            export PULSE_SERVER
        fi
        server=${PULSE_SERVER:-$(LC_ALL=C pactl info | sed -n 's/^Server String: //p')}
        if [[ -z $server ]]; then
            echo 'T8 needs a local sound server for file capture' >&2
            exit 1
        fi
        sink=t8_${take##*.}
        audio_module=$(pactl load-module module-null-sink "sink_name=$sink" rate=48000 channels=2 format=s16le)
        echo "T8 recording: $take/out.wav"
        # The guest device already mixes both programs into one stereo stream.
        boot_options=(-- -audiodev "pa,id=snd0,server=$server,timer-period=5000,out.name=$sink,out.mixing-engine=off,out.fixed-settings=off,out.latency=64000"
            -device virtio-sound-pci,audiodev=snd0)
        deploy_options=(--sound)
    fi
    while ! reply=$(bash "$ROOT/tools/qvm" up "$vm" --mem 4G --cpus 4 "${boot_options[@]}" 2>&1); do
        case "$reply" in
            *'limit reached:'*|*' MB free '*|*'lock busy'*)
                echo "Waiting for a free machine ($(guest_count) active)"
                sleep 60
                ;;
            *'did not answer ssh'*|*'stopped while booting'*)
                owns_guest=1
                echo 'T8 guest did not become ready' >&2
                exit 1
                ;;
            *) printf '%s\n' "$reply" >&2; exit 1 ;;
        esac
    done
    owns_guest=1
    echo "T8 fresh guest: $vm (4 GB, 4 processors)"
    bash scripts/deploy.sh "$vm" "${deploy_options[@]}"
fi

bash "$ROOT/tools/qvm" ssh "$vm" 'mkdir -p /tmp/qcv/t8'
if ! bash "$ROOT/tools/qvm" ssh "$vm" 'command -v llama-completion && command -v llama-bench' >/dev/null; then
    bash "$ROOT/tools/qvm" sudo "$vm" apk add llama.cpp llama.cpp-extras >"$out/packages.log" 2>&1
fi
guest_model=/tmp/qcv/t8/$model_name
pinned_model=/tmp/qcv/t8/.model-6dd44a1
if [[ -n ${QCV_MODEL:-} ]] ||
    ! bash "$ROOT/tools/qvm" ssh "$vm" "test -f $pinned_model && test -f $guest_model && test \$(wc -c <$guest_model) -eq 491400032"; then
    need_model
    # A caller's model can have the same size as the pinned model.
    bash "$ROOT/tools/qvm" ssh "$vm" "rm -f $pinned_model"
    bash "$ROOT/tools/qvm" put "$vm" "$model" "$guest_model"
    if [[ -z ${QCV_MODEL:-} ]]; then
        bash "$ROOT/tools/qvm" ssh "$vm" "touch $pinned_model"
    fi
fi
bash "$ROOT/tools/qvm" put "$vm" "$out/avas-designer" "$out/t8-ab-cpu" "$out/t8-memload" probes/4-C4/design.gbnf probes/4-C4/prompt.txt \
    profiles/un_r138_01.profile tests/target/t8-guest.sh tests/target/t8-valid.draft \
    tests/target/t8-invalid.draft tests/target/t8-start.sh tests/target/t8-ab-guest.sh /tmp/qcv/t8/
if [[ ${T8_PREPARE_ONLY:-0} == 1 ]]; then exit 0; fi
if (( fresh )); then
    before=$(guest_count)
    echo "T8 active guests before test: $before"
fi
if (( record )); then
    mode="audible:$seconds"
    # A small latency request stops the null sink from holding 2 s of sound, which lost most of a short warning.
    parec --latency-msec=20 --file-format=wav --device="$sink.monitor" --rate=48000 --channels=2 --format=s16le \
        "$take/out.wav" 2>"$take/capture.log" &
    recorder=$!
else
    mode="1:$setup"
fi
collect_logs=$record
bash "$ROOT/tools/qvm" sudo "$vm" sh /tmp/qcv/t8/t8-start.sh "$mode"
interval=45
if [[ $mode == 1:* || $seconds == 2 ]]; then interval=2; fi
seen=0 lost=0 reported_error=0
while true; do
    if (( record )) && ! kill -0 "$recorder" 2>/dev/null; then
        cat "$take/capture.log" >&2
        echo 'T8 RED: recording stopped before the session ended' >&2
        exit 1
    fi
    if snapshot=$(timeout 15s bash "$ROOT/tools/qvm" ssh "$vm" 'cd /tmp/qcv/t8 &&
        code=; if [ -f t8-run.status ]; then code=$(cat t8-run.status); fi
        cat t8-run.log || exit 1
        if [ -n "$code" ]; then printf "T8 remote exit=%s\n" "$code"; fi'); then
        lost=0
        mapfile -t lines < <(printf '%s' "$snapshot")
        for ((i=seen; i<${#lines[@]}; ++i)); do
            if [[ ${lines[i]} =~ ^T8\ remote\ exit=([0-9]+)$ ]]; then
                status=${BASH_REMATCH[1]}
                if (( fresh )); then
                    after=$(guest_count)
                    echo "T8 active guests before and after test: $before and $after"
                fi
                printf '%s\n' "${lines[i]}"
                if (( record )); then
                    printf '%s\n' "$snapshot" >"$take/guest.txt"
                    stop_guest || exit 1
                    echo "T8 active guests after cleanup: $(guest_count)"
                    stop_recording || { cat "$take/capture.log" >&2; exit 1; }
                    if (( status == 0 )); then
                        python3 tests/target/t8-audible.py "$take/out.wav" "$seconds"
                    fi
                fi
                exit "$status"
            fi
            printf '%s\n' "${lines[i]}"
        done
        seen=${#lines[@]}
        if [[ $snapshot == 'T8 RED:'* || $snapshot == *$'\nT8 RED:'* ]]; then
            if (( reported_error )); then
                if (( record )); then printf '%s\n' "$snapshot" >"$take/guest.txt"; fi
                echo 'T8 RED: the session reported an error without a final status' >&2
                exit 1
            fi
            reported_error=1
        fi
    elif (( ++lost == 4 )); then
        echo 'T8 RED: four consecutive result fetches failed' >&2
        exit 1
    fi
    sleep "$interval"
done
