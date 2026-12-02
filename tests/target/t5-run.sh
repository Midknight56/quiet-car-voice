#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
source ~/qnx800/qnxsdp-env.sh
vm=qcv-pkg-f
while true; do
    if reply=$(qvm up "$vm" 2>&1); then break; fi
    case "$reply" in
        *"limit reached:"*) echo 'Waiting for a free machine' >&2; sleep 60 ;;
        *"did not answer ssh"*|*"stopped while booting"*) qvm down "$vm"; echo 'Guest did not become ready'; exit 1 ;;
        *) echo "$reply" >&2; exit 1 ;;
    esac
done
trap 'qvm down "$vm"' EXIT
trap 'exit 130' INT TERM
bash scripts/deploy.sh "$vm"
bash tests/target/t5.sh "$vm"
