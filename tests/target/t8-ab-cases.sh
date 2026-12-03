#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."

rounds=${T8_AB_ROUNDS:-12}
cases=${T8_AB_CASES:-A B C D}
session_blocks=8063
session_plan() {
    local round setup
    for ((round=1; round<=rounds; ++round)); do
        for setup in $cases; do printf '%s %s %s\n' "$round" "$setup" "$session_blocks"; done
    done
}

if [[ $# == 1 && $1 == --plan ]]; then session_plan; exit 0; fi
[[ $# == 1 && $1 =~ ^[a-z0-9][a-z0-9-]{0,30}$ ]] || { echo 'Usage: T8_AB_CASES="E F D" T8_AB_ROUNDS=N t8-ab-cases.sh GUEST' >&2; exit 2; }
: "${QNX_TARGET:?source ~/qnx800/qnxsdp-env.sh first}"
vm=$1
run_qvm() { bash tools/qvm "$@"; }
guests=$(run_qvm list)
if awk -v guest="$vm" '$1 == guest && $2 == "active" { active=1 } END { exit !active }' <<<"$guests"; then
    echo "T8 AB needs a fresh guest. $vm is already active" >&2
    exit 1
fi

if [[ -z ${QCV_MODEL:-} ]]; then
    bash scripts/fetch-model.sh
elif [[ ! -r $QCV_MODEL || ! -f $QCV_MODEL ]]; then
    printf 'Model is missing or unreadable: %s\n' "$QCV_MODEL" >&2
    exit 1
fi
bash scripts/build.sh

owns_guest=0
stop_guest() {
    if (( owns_guest )); then
        run_qvm down "$vm" >/dev/null
        if ! run_qvm list | awk -v guest="$vm" '$1 == guest && $2 == "active" { active=1 } END { exit active }'; then
            echo "T8 AB guest still active: $vm" >&2
            exit 1
        fi
    fi
}
trap stop_guest EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
if reply=$(run_qvm up "$vm" --mem 4G --cpus 4 -- -append '-c model:0xe -- --' 2>&1); then
    owns_guest=1
else
    case $reply in *'did not answer ssh'*|*'stopped while booting'*) owns_guest=1 ;; esac
    printf '%s\n' "$reply" >&2
    exit 1
fi
echo "T8 AB fresh guest: $vm (4 GB, 4 processors)"
bash scripts/deploy.sh "$vm"
T8_SETUP=A T8_PREPARE_ONLY=1 bash tests/target/t8.sh "$vm"
run_qvm sudo "$vm" sh /tmp/qcv/t8/t8-guest.sh ab-prepare

mkdir -p build/t8
out=build/t8/ab-sessions.txt
: >"$out"
while read -r round setup _blocks; do
    active=$(run_qvm list | awk '$2 == "active" { count++ } END { print count+0 }')
    run_qvm sudo "$vm" sh /tmp/qcv/t8/t8-guest.sh "ab:$setup" "$round" "$active" | tee -a "$out"
done < <(session_plan)

awk -v cases_list="$cases" -v expected_sessions="$rounds" -v expected_blocks="$session_blocks" '
    /^T8-AB session=/ {
        for (i = 2; i <= NF; i++) { split($i, field, "="); value[field[1]] = field[2] }
        setup = value["case"]
        if (value["blocks"] != expected_blocks || value["session"] != ++sessions[setup]) { bad=1; exit }
        late[setup] += value["late_blocks"]
        blocks[setup] += value["blocks"]
        if (value["worst_late_ns"] > finish[setup]) finish[setup] = value["worst_late_ns"]
        if (value["model_busy_cpus"] == "unverified") unverified[setup]++
        split(value["late_by_cpu"], cpu, ",")
        for (i = 1; i <= 4; i++) by_cpu[setup,i] += cpu[i]
    }
    END {
        if (bad) exit 1
        n = split(cases_list, cases, " ")
        for (i = 1; i <= n; i++) if (sessions[cases[i]] != expected_sessions) exit 1
        for (i = 1; i <= n; i++) {
            c = cases[i]
            printf "T8-AB total case=%s sessions=%d blocks=%d late_blocks=%d worst_late_ns=%.0f late_by_cpu=%d,%d,%d,%d unverified_load_sessions=%d\n",
                c, sessions[c], blocks[c], late[c], finish[c], by_cpu[c,1], by_cpu[c,2], by_cpu[c,3], by_cpu[c,4], unverified[c]
        }
    }
' "$out" | tee -a "$out"
