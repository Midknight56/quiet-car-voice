#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
vm=${1:?usage: deploy.sh MACHINE}
names=(avas-engine avas-guard avas-vehicle avas-meter avas-studio)
files=()
for name in "${names[@]}"; do files+=("build/x86_64/$name"); done
qvm ssh "$vm" mkdir -p /tmp/qcv
qvm put "$vm" "${files[@]}" /tmp/qcv/
qvm ssh "$vm" 'chmod 755 /tmp/qcv/avas-*'
