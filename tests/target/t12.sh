#!/usr/bin/env bash
# T12 in its own guest: install the boot script, restart the guest on the same disk, then check the start order.
set -euo pipefail
cd "$(dirname "$0")/../.."
ROOT=$PWD
vm=${1:?usage: t12.sh MACHINE}
qvm() { bash "$ROOT/tools/qvm" "$@"; }
guest_count() { qvm list | awk '$2 == "active" { count++ } END { print count+0 }'; }
owns_guest=0
stop_guest() { if (( owns_guest )); then qvm down "$vm" || return 1; owns_guest=0; fi; }
start_guest() {
    local reply
    while ! reply=$(qvm up "$vm" "$@" 2>&1); do
        case "$reply" in
            *'limit reached:'*|*' MB free '*|*'lock busy'*) echo "Waiting for a free machine ($(guest_count) active)"; sleep 60 ;;
            *'did not answer ssh'*|*'stopped while booting'*) owns_guest=1; echo 'Guest did not become ready'; exit 1 ;;
            *) printf '%s\n' "$reply" >&2; exit 1 ;;
        esac
    done
    owns_guest=1
}
trap stop_guest EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
bash scripts/build.sh >/dev/null
echo "Active guests before boot: $(guest_count)"
start_guest -- -no-reboot
bash scripts/deploy.sh "$vm" --boot
# A clean shutdown writes the installed files to the disk before the restart.
qvm sudo "$vm" 'on -d shutdown -q </dev/null >/dev/null 2>&1' || :
state=
for attempt in {1..15}; do
    state=$(qvm list | awk -v guest="$vm" '$1 == guest { print $2 }')
    [[ $state == inactive ]] && break
    sleep 1
done
[[ $state == inactive ]] || { echo "T12 FAIL: guest did not shut down" >&2; exit 1; }
stop_guest
start_guest --keep -- -no-reboot
bash tests/target/t12-boot-order.sh "$vm"
echo "Active guests after check: $(guest_count)"
