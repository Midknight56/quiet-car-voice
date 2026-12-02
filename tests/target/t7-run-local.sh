#!/bin/bash
set -euo pipefail
source ~/qnx800/qnxsdp-env.sh
make -C tests/host test CASE=4-G
bash scripts/build.sh
vm=qcv-pkg-g
trap 'qvm down "$vm"' EXIT
while true; do
    if note=$(qvm up "$vm" 2>&1); then
        echo "Guest ready: $vm"
        break
    fi
    case "$note" in
        *'limit reached'*) echo 'Machine limit reached. Retrying in 60 seconds.'; sleep 60 ;;
        *) printf '%s\n' "$note" >&2; exit 1 ;;
    esac
done
bash scripts/deploy.sh "$vm"
bash tests/target/t7.sh "$vm"
