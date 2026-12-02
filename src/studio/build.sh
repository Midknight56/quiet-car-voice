#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
: "${QNX_TARGET:?source ~/qnx800/qnxsdp-env.sh first}"
for arch in x86_64 aarch64le; do
    mkdir -p "build/$arch"
    qcc "-Vgcc_nto$arch" -std=gnu11 -D_QNX_SOURCE -Wall -Wextra -Werror -O2 \
        -Iinclude -Isrc/dsp src/studio/*.c src/dsp/*.c -lsocket -lcrypto -lm \
        -o "build/$arch/avas-studio"
    echo "$arch built avas-studio"
done
