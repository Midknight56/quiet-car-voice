#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."

plan=$(bash tests/target/t8-ab.sh --plan)
expected=$(for ((round=1; round<=12; ++round)); do
    for case_name in A B C D; do echo "$round $case_name 8063"; done
done)
[[ $plan == "$expected" ]]
echo '4-M plan PASS: 48 sessions, A B C D in every round, 8063 blocks each'

mkdir -p build
scratch=$(mktemp -d "$PWD/build/t8-ab-test.XXXXXX")
trap 'rm -rf -- "$scratch"' EXIT
export T8_AB_TEST_DIR=$scratch
mkdir -p "$scratch"/{tools,scripts,tests/target}
cp tests/target/t8-ab.sh "$scratch/tests/target/"
for script in fetch-model build deploy; do printf 'exit 0\n' >"$scratch/scripts/$script.sh"; done
cat >"$scratch/tests/target/t8.sh" <<'SH'
[[ $T8_SETUP == A && $T8_PREPARE_ONLY == 1 && $1 == fake-guest ]]
SH
cat >"$scratch/tools/qvm" <<'SH'
#!/bin/bash
set -eu
cd "$T8_AB_TEST_DIR"
case $1 in
    list)
        echo 'neighbor active'
        if [[ -f active ]]; then echo 'fake-guest active'; fi
        ;;
    up)
        [[ $# == 9 && $2 == fake-guest && $3 == --mem && $4 == 4G && $5 == --cpus && $6 == 4 &&
            $7 == -- && $8 == -append && $9 == '-c model:0xe -- --' && ! -f active ]]
        touch active
        ;;
    down) [[ $2 == fake-guest ]]; rm active ;;
    sudo)
        [[ $2 == fake-guest && $3 == sh && $4 == /tmp/qcv/t8/t8-guest.sh && -f active ]]
        if [[ $5 == ab-prepare ]]; then touch ready; exit 0; fi
        [[ -f ready && $5 == ab:[ABCD] && $7 == 2 ]]
        setup=${5#*:}
        if [[ ${T8_AB_TEST_STOP:-} == "$setup" ]]; then exit 19; fi
        echo "$6 $setup 8063" >>calls
        late=1 cpus=1,0,0,0 busy=4 wake=12
        case $setup in
            B) busy=3 ;;
            C) busy=unverified; cpus=0,1,0,0; wake=25 ;;
            D) busy=none; cpus=0,0,0,0; wake=7; late=0 ;;
        esac
        echo "T8-AB session=$6 blocks=8063 late_blocks=$late model_busy_cpus=$busy case=$setup worst_wake_ns=$wake late_by_cpu=$cpus active_guests=$7"
        ;;
    *) exit 2 ;;
esac
exit 0
SH

QNX_TARGET=testing QCV_MODEL= bash "$scratch/tests/target/t8-ab.sh" fake-guest >"$scratch/result" || {
    echo '4-M driver RED: mock sessions did not complete'; exit 1;
}
[[ $(cat "$scratch/calls") == "$plan" && ! -f $scratch/active ]]
grep -qx 'T8-AB total case=A sessions=12 blocks=96756 late_blocks=12 worst_wake_ns=12 late_by_cpu=12,0,0,0 unverified_load_sessions=0' "$scratch/result"
grep -qx 'T8-AB total case=B sessions=12 blocks=96756 late_blocks=12 worst_wake_ns=12 late_by_cpu=12,0,0,0 unverified_load_sessions=0' "$scratch/result"
grep -qx 'T8-AB total case=C sessions=12 blocks=96756 late_blocks=12 worst_wake_ns=25 late_by_cpu=0,12,0,0 unverified_load_sessions=12' "$scratch/result"
grep -qx 'T8-AB total case=D sessions=12 blocks=96756 late_blocks=0 worst_wake_ns=7 late_by_cpu=0,0,0,0 unverified_load_sessions=0' "$scratch/result"
status=0
T8_AB_TEST_STOP=C QNX_TARGET=testing QCV_MODEL= bash "$scratch/tests/target/t8-ab.sh" fake-guest >"$scratch/aborted" || status=$?
[[ $status == 19 && ! -f $scratch/active ]]
echo '4-M driver PASS: totals, launch count, and cleanup after success and interruption'

source tests/target/t8-ab-guest.sh
cd "$scratch"
pidin() {
    [[ $* == '-F %a %b %p' ]]
    printf ' PID TID PRIO\n 100 1 60f\n 200 1 62f\n 300 1 8r\n 300 2 8r\n 300 4 5o\n 400 1 10r\n'
}
[[ $(sample_scheduler 100 200 300) == 'engine_sched=1:60f guard_sched=1:62f model_threads=3 model_sched=1:8r,2:8r,4:5o' ]]
[[ $(sample_scheduler 100 200 '') == 'engine_sched=1:60f guard_sched=1:62f model_threads=0 model_sched=none' ]]
if sample_scheduler 100 200 999; then exit 1; fi
printf 'engine worst_wake_ns=32\nengine blocks=8063 speed_milli_kmh=5000 elapsed_ns=1 late_blocks=2 worst_late_ns=9\n' >engine.log
printf '2 2 7 9\n4 0 5 6\n' >late.blocks
[[ $(read_blocks 8063 A) == '2 9 32 1,0,1,0' ]]
if read_blocks 8063 B; then exit 1; fi
if read_blocks 8062 A; then exit 1; fi
printf 'engine worst_wake_ns=3\nengine blocks=8063 speed_milli_kmh=5000 elapsed_ns=1 late_blocks=0 worst_late_ns=0\n' >engine.log
: >late.blocks
[[ $(read_blocks 8063 D) == '0 0 3 0,0,0,0' ]]
echo '4-M readback PASS: model thread list, late block counts, and bad input checks'
