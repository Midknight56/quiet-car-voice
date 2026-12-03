#!/bin/bash
# Run each check on the same fresh guest. Keep each check's full output.
set -uo pipefail
cd "$(dirname "$0")/.." || exit 1
ROOT=$PWD
vm=${1:-qcv-gate}
if [[ $# -gt 1 || ! $vm =~ ^qcv-[a-z0-9-]+$ ]]; then
    echo 'Usage: gate.sh [qcv-machine-name]' >&2
    exit 2
fi
mkdir -p build || exit 1
logs=$(mktemp -d build/gate.XXXXXX) || exit 1
rows=()
red=0
setup_problem=
owns_guest=0

cleanup() {
    if (( owns_guest )); then
        bash "$ROOT/tools/qvm" down "$vm" || return 1
        owns_guest=0
    fi
}
trap cleanup EXIT
trap 'exit 130' INT TERM

setup() {
    if [[ -z ${QNX_TARGET:-} ]]; then
        echo 'Source ~/qnx800/qnxsdp-env.sh before running the gate'
        return 1
    fi
    bash scripts/build.sh || return 1
    local guests reply
    guests=$(bash "$ROOT/tools/qvm" list) || return 1
    if awk -v name="$vm" '$1 == name && $2 == "active" { active=1 } END { exit !active }' <<<"$guests"; then
        echo "Guest $vm is already running. Choose a fresh name"
        return 1
    fi
    while ! reply=$(bash "$ROOT/tools/qvm" up "$vm" 2>&1); do
        case "$reply" in
            *"limit reached:"*) echo 'Waiting for a free machine'; sleep 60 ;;
            *"did not answer ssh"*|*"stopped while booting"*)
                owns_guest=1
                echo 'Guest did not become ready'
                return 1
                ;;
            *) printf '%s\n' "$reply"; return 1 ;;
        esac
    done
    owns_guest=1
    echo "Fresh guest: $vm"
    bash scripts/deploy.sh "$vm"
}

guest_count() {
    bash "$ROOT/tools/qvm" list | awk '$2 == "active" { count++ } END { print count+0 }'
}

t1() {
    local result=0
    make -C tests/host test CASE=4-A || result=1
    make -C tests/host test CASE=4-B || result=1
    return "$result"
}

t2() {
    local result=0
    make -C tests/host test CASE=4-C || result=1
    target tools/avas-meter-test.sh "$vm" || result=1
    return "$result"
}

target() {
    local script=$1
    shift
    if [[ ! -f $script ]]; then
        echo "missing $script"
        return 1
    fi
    bash "$script" "$@"
}

run_case() {
    local id=$1 label=$2
    shift 2
    local start end result=PASS last details="$logs/$id.txt" raw="$logs/case.tmp"
    start=$(guest_count) || start=unavailable
    echo "$id starting. Active guests: $start"
    if [[ -n $setup_problem ]]; then
        echo "$setup_problem" >"$raw"
        result=RED
    elif ! "$@" >"$raw" 2>&1; then
        result=RED
    fi
    end=$(guest_count) || end=unavailable
    if [[ $start == unavailable || $end == unavailable ]]; then
        echo 'Could not count active guests' >>"$raw"
        result=RED
    fi
    awk -v context="[guests start=$start end=$end]" -v test="$id" \
        '{print test, context, $0}' "$raw" >"$details" || exit 1
    cat "$details"
    last=$(awk 'NF {line=$0} END {print line}' "$raw" | tr '|' '/')
    # Rows with a headline number carry it in the table, not only in the full output.
    local key=${KEY_LINES[$id]:-}
    if [[ -n $key ]]; then
        local found
        found=$(grep -E "$key" "$raw" | sed -E 's/^\[[^]]*\] //' | paste -sd ';' - | sed 's/;/; /g' | tr '|' '/')
        [[ -n $found ]] && last=$found
    fi
    rm -f "$raw"
    rows+=("| $id | $label | $result | $start to $end | ${last:0:300} |")
    if [[ $result == RED ]]; then red=$((red + 1)); fi
}

declare -A KEY_LINES=(
    [T5]='T5 kills: '
    [T9]='sound sink overruns=|Longest handover silence'
)
if ! setup; then setup_problem='Gate setup incomplete. See the setup output above'; fi
run_case S0 'Vehicle, engine, capture and guard' target tests/target/s0.sh --running "$vm"
run_case T1 'Pitch, levels, design and rules' t1
run_case T2 'Meter reference signals' t2
run_case T3 'Vehicle updates and stale data' target tests/target/t3.sh "$vm"
run_case T4 'Engine captures at speed' target tests/target/t4.sh "$vm"
run_case T5 'Guard takeover' target tests/target/t5.sh "$vm"
run_case T6 'Reverse, standstill and markets' target tests/target/t6.sh "$vm"
run_case T7 'Designer page to capture' target tests/target/t7.sh "$vm"
# T8 checks a model draft and a 2 second mixed warning under model load (zero audible gaps).
# The 30 minute check runs alone: T8_SETUP=A T8_PREPARE_ONLY=0 bash tests/target/t8.sh --fresh GUEST (evidence/t8-audible.md).
run_case T8 'Design from words and a 2 second warning under load' env T8_SETUP=A T8_PREPARE_ONLY=0 bash tests/target/t8.sh --fresh --audible-smoke "$vm-t8"
run_case T9 'Sound device pitches and guard takeover' target tests/target/t9.sh "$vm-t9"
run_case T10 'Guard follows the active engine profile' target tests/target/t10.sh "$vm"
run_case T12 'Service start order at boot' target tests/target/t12.sh "$vm-t12"

{
    echo '# Quiet Car Voice gate'
    echo
    echo '| Test | Checks | Result | Active guests before and after | Key line |'
    echo '| --- | --- | --- | --- | --- |'
    printf '%s\n' "${rows[@]}"
    echo
    echo "Red: $red of ${#rows[@]}."
    echo "Full output: $logs"
} | tee "$logs/summary.md"
cleanup || exit 1
(( red == 0 ))
