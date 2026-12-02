#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
: "${QNX_TARGET:?source ~/qnx800/qnxsdp-env.sh first}"
flags=(-std=gnu11 -D_QNX_SOURCE -Wall -Wextra -Werror -O2 -Iinclude -Isrc/dsp)
for arch in x86_64 aarch64le; do
    out=build/$arch
    mkdir -p "$out"
    cc=(qcc "-Vgcc_nto$arch" "${flags[@]}")
    "${cc[@]}" -DAVAS_ENABLE_SOUND src/engine/*.c src/dsp/*.c -lasound -lm -o "$out/avas-engine"
    "${cc[@]}" -DAVAS_ENABLE_SOUND src/guard/*.c src/engine/sound_sink.c -lasound -o "$out/avas-guard"
    "${cc[@]}" src/vehicle/main.c -o "$out/avas-vehicle"
    "${cc[@]}" tools/avas-meter.c src/dsp/*.c -lm -o "$out/avas-meter"
    "${cc[@]}" src/studio/*.c src/dsp/*.c -lsocket -lcrypto -lm -o "$out/avas-studio"
    echo "$arch built avas-engine avas-guard avas-vehicle avas-meter avas-studio"
done
