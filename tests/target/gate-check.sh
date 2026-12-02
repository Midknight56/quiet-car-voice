#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p build
fixture=$(mktemp -d "$PWD/build/gate-check.XXXXXX")
trap 'rm -r -- "$fixture"' EXIT
mkdir -p "$fixture"/{bin,scripts,tests/target,tests/host,tools}
cp scripts/gate.sh "$fixture/scripts/"
cd "$fixture"

export GATE_CALLS="$fixture/calls" QNX_TARGET=/fixture
export PATH="$fixture/bin:$PATH"
cat >tools/qvm <<'SH'
#!/bin/bash
echo "qvm $*" >>"$GATE_CALLS"
if [[ $1 == list ]]; then
    printf 'NAME STATE SSH\nother active 22001\nidle inactive 22002\n'
    if [[ -e "$GATE_CALLS.active" ]]; then printf 'qcv-gate-check active 22000\n'; fi
elif [[ $1 == up ]]; then
    touch "$GATE_CALLS.active"
elif [[ $1 == down ]]; then
    rm -f "$GATE_CALLS.active"
fi
SH
cat >bin/make <<'SH'
#!/bin/bash
echo "make $*" >>"$GATE_CALLS"
SH
chmod +x bin/make
for script in scripts/{build,deploy}.sh tests/target/{s0,t3,t4,t5,t6,t7,t9,t10}.sh tools/avas-meter-test.sh; do
    cat >"$script" <<'SH'
echo "${0##*/} $*" >>"$GATE_CALLS"
echo 'engine worst_late_ns=12'
[[ ${BROKEN_CASE-} != "${0##*/}" ]]
SH
done

run_gate() {
    : >"$GATE_CALLS"
    status=0
    bash scripts/gate.sh qcv-gate-check >gate.out 2>&1 || status=$?
    if ! diff -u <(printf '%s\n' 'qvm up qcv-gate-check' 'qvm down qcv-gate-check') \
                 <(awk '$2 == "up" || $2 == "down"' calls); then
        cat gate.out
        echo 'Gate check RED: expected one fresh guest and cleanup'
        exit 1
    fi
    grep -q 'deploy.sh qcv-gate-check' calls
    grep -q 's0.sh --running qcv-gate-check' calls
    for case in 4-A 4-B 4-C; do grep -q "CASE=$case" calls; done
    for case in avas-meter-test t3 t4 t5 t6 t7; do
        grep -q "$case.sh qcv-gate-check" calls
    done
    grep -Eq 'guests.*2.*worst_late_ns=12|worst_late_ns=12.*guests.*2' gate.out
}

run_gate
[[ $status != 0 ]]
grep -q 'missing tests/target/t8.sh' gate.out
grep -Eq '\| T8 .* RED ' gate.out

cp tests/target/t7.sh tests/target/t8.sh
export BROKEN_CASE=t5.sh
run_gate
[[ $status != 0 ]]
grep -Eq '\| T5 .* RED ' gate.out
grep -Eq '\| T8 .* PASS ' gate.out

unset BROKEN_CASE
run_gate
[[ $status == 0 ]]
grep -Eq 'Red: 0 of 11' gate.out
echo 'Gate check PASS: missing case, broken case, all pass, guest count and cleanup'
