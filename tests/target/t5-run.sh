#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
ROOT=$PWD
source ~/qnx800/qnxsdp-env.sh
vm=qcv-pkg-f
while true; do
    if reply=$(bash "$ROOT/tools/qvm" up "$vm" 2>&1); then break; fi
    case "$reply" in
        *"limit reached:"*) echo 'Waiting for a free machine' >&2; sleep 60 ;;
        *"did not answer ssh"*|*"stopped while booting"*) bash "$ROOT/tools/qvm" down "$vm"; echo 'Guest did not become ready'; exit 1 ;;
        *) echo "$reply" >&2; exit 1 ;;
    esac
done
trap 'bash "$ROOT/tools/qvm" down "$vm"' EXIT
trap 'exit 130' INT TERM
bash scripts/deploy.sh "$vm"
bash tests/target/t5.sh "$vm"
