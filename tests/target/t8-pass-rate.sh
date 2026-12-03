#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."

prompts=tests/target/t8-prompts.txt
prefix=tests/target/t8-pass-rate
scorer=tests/target/t8-follow.py
columns=$'seed\trequest\tdecision\treason\tactive design\tengine\tattempts\tdraft\tcapture readings'

if [[ ${1:-} == --verify && $# == 1 ]]; then
    python3 "$scorer" --verify "$prompts" "$prefix-before.txt" "$prefix-after.txt"
    exit
fi
if [[ $# != 1 || ! $1 =~ ^quiet-car-voice-g8[0-9]$ ]]; then
    echo 'Usage: t8-pass-rate.sh MACHINE | --verify' >&2
    exit 2
fi
: "${QNX_TARGET:?source the installed kit first}"
vm=$1
out=build/t8-pass-rate
mkdir -p "$out"
qvm() { bash tools/qvm "$@"; }
guest_count() { awk '$2 == "active" { count++ } END { print count+0 }'; }
guest_active() {
    awk -v name="$vm" '$1 == name && $2 == "active" { active=1 } END { exit !active }'
}
owns_guest=0
finish() {
    local status=$? guests
    trap - EXIT
    if (( owns_guest )); then qvm down "$vm" >/dev/null || status=1; fi
    guests=$(qvm list) || exit 1
    echo "Active guests after shutdown: $(guest_count <<<"$guests")"
    if (( owns_guest )) && guest_active <<<"$guests"; then
        echo 'The test guest is still active' >&2
        status=1
    fi
    exit "$status"
}
trap finish EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

awk '{ sub(/\r$/, ""); if ($0 == "" || index($0, "\t") || seen[$0]++) exit 1; print }
    END { if (NR != 50) exit 1 }' "$prompts" >"$out/t8-prompts.txt"
bash scripts/fetch-model.sh >"$out/model.log" 2>&1 || { echo 'Could not prepare the pinned model' >&2; exit 1; }
while true; do
    guests=$(qvm list)
    if guest_active <<<"$guests"; then
        echo 'A fresh test guest is required' >&2
        exit 1
    fi
    count=$(guest_count <<<"$guests")
    pc_kb=$(powershell.exe -NoProfile -Command "(Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory" | tr -d '\r\n ')
    if [[ ! $pc_kb =~ ^[0-9]+$ ]]; then
        echo 'Could not read free memory on the PC' >&2
        exit 1
    fi
    if (( count > 12 || pc_kb < 16 * 1024 * 1024 )); then
        echo "Waiting for a test guest slot and memory ($count active)"
        sleep 60
        continue
    fi
    echo "Active guests before boot: $count"
    if reply=$(qvm up "$vm" --mem 4G --cpus 4 2>&1); then
        owns_guest=1
        break
    fi
    case "$reply" in
        *'limit reached:'*|*' MB free '*|*'lock busy'*) echo 'Waiting for a free machine'; sleep 60 ;;
        *'already up'*) echo 'A fresh test guest is required' >&2; exit 1 ;;
        *) owns_guest=1; echo 'Could not prepare the test guest' >&2; exit 1 ;;
    esac
done

bash scripts/deploy.sh "$vm"
env -u QCV_MODEL T8_PREPARE_ONLY=1 bash tests/target/t8.sh "$vm"
qvm put "$vm" "$out/t8-prompts.txt" tests/target/t8-pass-rate-guest.sh src/ai-designer/retry.sh /tmp/qcv/t8/
qvm sudo "$vm" sh /tmp/qcv/t8/t8-pass-rate-guest.sh setup

guests=$(qvm list)
echo "Active guests before the paired run: $(guest_count <<<"$guests")"
rows=$out/rows.tsv
: >"$rows"
for ((seed=1; seed<=50; seed++)); do
    qvm sudo "$vm" sh /tmp/qcv/t8/t8-pass-rate-guest.sh "$seed" >"$out/prompt.tsv"
    cat "$out/prompt.tsv" >>"$rows"
    echo "Recorded prompt $seed of 50"
done
guests=$(qvm list)
echo "Active guests after the paired run: $(guest_count <<<"$guests")"

for mode in before after; do
    report=$out/$mode.txt
    {
        printf '%s\n' "$columns"
        awk -F '\t' -v mode="$mode" '$1 == mode {
            sub(/^[^\t]*\t/, "")
            if ($0 ~ /\t$/) $0 = $0 "none"
            print
        }' "$rows"
        printf '\n'
    } >"$report"
    python3 "$scorer" "$report" >>"$report"
done
python3 "$scorer" --verify "$prompts" "$out/before.txt" "$out/after.txt"
cp "$out/before.txt" "$prefix-before.txt"
cp "$out/after.txt" "$prefix-after.txt"
