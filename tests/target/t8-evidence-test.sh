#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p build
scratch=$(mktemp -d "$PWD/build/t8-evidence.XXXXXX")
trap 'rm -rf -- "$scratch"' EXIT
export T8_TEST_DIR=$scratch
mkdir -p "$scratch"/{bin,tools,scripts,tests/target,src/ai-designer,guest}
cp tests/target/{t8.sh,t8-audible.py} "$scratch/tests/target/"
printf 'exit 0\n' >"$scratch/src/ai-designer/build.sh"
printf 'qcv_sound_files() { :; }\n' >"$scratch/scripts/deploy.sh"
touch "$scratch/model"

cat >"$scratch/bin/qcc" <<'SH'
#!/bin/sh
exit 0
SH
cat >"$scratch/bin/pactl" <<'SH'
#!/bin/sh
case $1 in
    info) echo 'Server String: test' ;;
    load-module) echo 1 ;;
    unload-module) : ;;
    *) exit 2 ;;
esac
SH
cat >"$scratch/bin/parec" <<'PY'
#!/usr/bin/env python3
import os
from pathlib import Path
import signal
import sys
import wave

signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
with wave.open(sys.argv[-1], "wb") as recording:
    recording.setparams((2, 2, 48000, 0, "NONE", "not compressed"))
    tone = b"\x01\x00\x01\x00"
    recording.writeframes(tone * 1024 + bytes(636 * 4) + tone * (96000 - 1024 - 636))
Path(os.environ["T8_TEST_DIR"], "recording-ready").touch()
while True:
    signal.pause()
PY
cat >"$scratch/tools/qvm" <<'SH'
#!/bin/bash
set -eu
case $1 in
    up) touch "$T8_TEST_DIR/active" ;;
    down) rm "$T8_TEST_DIR/active" ;;
    list) if [[ -f $T8_TEST_DIR/active ]]; then echo 'test-guest active fake'; fi ;;
    put|sudo) : ;;
    ssh)
        [[ -f $T8_TEST_DIR/active ]] || exit 255
        case $3 in
            *t8-run.log*)
                until [[ -f $T8_TEST_DIR/recording-ready ]]; do sleep 0.01; done
                case $T8_TEST_CASE in
                    checker) echo 'T8 remote exit=0' ;;
                    guest) echo 'T8 remote exit=7' ;;
                    no-status) echo 'T8 RED: session ended early' ;;
                esac
                ;;
            'cat /tmp/qcv/t8/'*) cat "$T8_TEST_DIR/guest/${3##*/}" ;;
        esac
        ;;
    *) exit 2 ;;
esac
SH
chmod +x "$scratch/bin/"*

logs=(guard.log guard-errors.log engine.log engine-errors.log late.blocks)
for log in "${logs[@]}"; do printf 'test contents for %s\n\n' "$log" >"$scratch/guest/$log"; done

run_case() {
    local test_case=$1 expected_status=$2 expected_line=$3
    shift 3
    local result take log status=0 missing=0
    rm -f "$scratch/recording-ready"
    result=$(PATH="$scratch/bin:$PATH" QNX_TARGET=testing QCV_MODEL="$scratch/model" T8_TEST_CASE="$test_case" \
        timeout 15s bash "$scratch/tests/target/t8.sh" --fresh --audible-smoke test-guest 2>&1) || status=$?
    if [[ $status != "$expected_status" || $result != *"$expected_line"* || -e $scratch/active ]]; then
        printf 'T8 evidence RED: %s returned %s, expected %s and guest cleanup\n%s\n' \
            "$test_case" "$status" "$expected_status" "$result"
        return 1
    fi
    take=$(sed -n 's|^T8 recording: \(.*\)/out.wav$|\1|p' <<<"$result")
    for log in "$@"; do
        if ! cmp -s "$scratch/guest/$log" "$take/$log"; then
            printf 'T8 evidence RED: %s did not keep %s\n' "$test_case" "$log"
            missing=1
        fi
    done
    if (( missing )); then return 1; fi
    printf 'T8 evidence PASS: %s kept the available logs before guest cleanup\n' "$test_case"
}

failed=0
run_case checker 1 'gaps=1 longest_silent_frames=636' "${logs[@]}" || failed=1
run_case guest 7 'T8 remote exit=7' "${logs[@]}" || failed=1
rm "$scratch/guest/late.blocks"
run_case no-status 1 'T8 RED: the session reported an error without a final status' "${logs[@]:0:4}" || failed=1
exit "$failed"
