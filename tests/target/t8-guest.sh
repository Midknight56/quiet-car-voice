#!/bin/sh
set -eu
cd /tmp/qcv/t8
chmod 755 avas-designer t8-cpu
smoke=$1
case $smoke in 0|1) ;; *) exit 2 ;; esac
plugin=/usr/lib/llama.cpp/libggml-vulkan.so
hidden=$plugin.t8-disabled
vehicle= guard= writer= engine= model_pid= model_launcher=
cleanup() {
    for pid in $engine $writer $guard $vehicle $model_pid $model_launcher; do
        kill "$pid" 2>/dev/null || :
    done
    wait || :
    if [ -e "$hidden" ]; then mv "$hidden" "$plugin"; fi
    rm -f load.pcm
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
fail() { echo "T8 RED: $*" >&2; exit 1; }

./avas-designer host t8-valid.draft un_r138_01.profile active.design
grep -qx '# proposal_source=host' active.design
cp active.design previous.design
if ./avas-designer host t8-invalid.draft un_r138_01.profile active.design >refusal.log 2>&1; then
    echo 'T8 RED: invalid proposal accepted'; exit 1
fi
grep -q 'pitch rise' refusal.log
cmp active.design previous.design
echo 'T8 PASS: host source, checker refusal and active file preserved'

if [ -e "$plugin" ]; then mv "$plugin" "$hidden"; fi
model=qwen2.5-0.5b-instruct-q4_k_m.gguf
export OPENBLAS_NUM_THREADS=1
if on -p 8 llama-completion -m "$model" -t 4 -ngl 0 -c 512 -n 128 --seed 1 --temp 0.2 \
    --no-display-prompt -no-cnv --grammar-file design.gbnf -f prompt.txt \
    </dev/null >guest.draft 2>generation.log; then
    :
else
    status=$?
    printf 'T8 RED: model generation exited %s\n' "$status" >&2
    {
        echo 'T8 generation.log (last 30 lines)'
        tail -n 30 generation.log || :
        echo 'T8 memory (pidin info)'
        pidin info || :
        echo 'T8 space under /tmp (df -k /tmp)'
        df -k /tmp || :
    } >&2
    exit "$status"
fi
./avas-designer guest guest.draft un_r138_01.profile active.design
grep -qx '# proposal_source=guest' active.design
echo 'T8 PASS: guest model proposal checked. The CPU back end is used.'

../avas-vehicle 5000 >vehicle.log 2>&1 &
vehicle=$!
../avas-guard >guard.log 2>&1 &
guard=$!
waitfor /dev/vehicle 8
waitfor /dev/name/local/avas_guard 8
awk 'BEGIN { for (i=0; i<120000; ++i) print "50 5000 drive 0 1" }' >load.cycle
../avas-vehicle --replay load.cycle >writer.log 2>&1 &
writer=$!

rm -f model.pid
on -p 8 sh -c 'echo "$$" >model.pid; exec llama-bench "$@"' \
    sh -m "$model" -t 4 -ngl 0 -p 512 -n 0 -r 100000 --poll 100 \
    </dev/null >model.log 2>&1 &
model_launcher=$!
sleep 15
model_pid=$(cat model.pid)

blocks=0 late=0 round=0 load_misses=0
run_session() {
    seconds=$1
    round=$((round + 1))
    ./t8-cpu "$model_pid" >cpu.before || fail "could not sample the model before session $round"
    ../avas-engine load.pcm "$seconds" active.design un_r138_01.profile >engine.log 2>&1 &
    engine=$!
    wait "$engine" || fail "engine did not finish session $round"
    engine=
    ./t8-cpu "$model_pid" >cpu.after || fail "could not sample the model after session $round"
    kill -0 "$writer" || fail "vehicle sample writer stopped during session $round"
    expected=$(((seconds * 48000 + 255) / 256))
    counts=$(awk -v blocks="$expected" '
        /^engine blocks=[0-9]+ speed_milli_kmh=5000 elapsed_ns=[0-9]+ late_blocks=[0-9]+ worst_late_ns=[0-9]+$/ {
            split($2, count, "="); split($5, late, "="); split($6, worst, "=");
            if (count[2] == blocks && late[2] <= count[2] && ((late[2] == 0) == (worst[2] == 0))) {
                ++reports; print count[2], late[2];
            }
        }
        END { if (reports != 1 || NR != 1) exit 1 }
    ' engine.log) || fail "unexpected engine report for session $round"
    tail -n 1 guard.log | grep -Eq "^guard pulses=$expected worst_gap_ns=[0-9]+ sequence_errors=0$" ||
        fail "guard pulse count did not match session $round"
    test "$(wc -c <load.pcm)" -eq "$((expected * 1024))" || fail "capture size did not match session $round"
    blocks=$((blocks + ${counts% *}))
    late=$((late + ${counts#* }))
    # A total of 3.5 CPU shares requires at least half of each of the four CPUs.
    busy=$(awk 'NR == FNR { begin[FNR] = $1; next }
        FNR == 1 { span = $1 - begin[1] }
        FNR == 2 && span > 0 { busy = ($1 - begin[2]) / span >= 3.5 }
        END { print busy ? "4" : "unverified" }' cpu.before cpu.after)
    printf 'T8 session=%s blocks=%s late_blocks=%s total_blocks=%s total_late=%s model_busy_cpus=%s\n' \
        "$round" "${counts% *}" "${counts#* }" "$blocks" "$late" "$busy"
    if [ "$busy" != 4 ]; then load_misses=$((load_misses + 1)); fi
}

if [ "$smoke" = 1 ]; then
    run_session 2
    test "$blocks" -eq 375
    test "$load_misses" -eq 0
    exit 0
fi

# Whole second sessions use the engine's current command. The total is exact.
while [ "$round" -lt 104 ]; do run_session 43; done
while [ "$round" -lt 125 ]; do run_session 41; done
test "$blocks" -eq 1000000
printf 'T8 load total_blocks=%s total_late=%s unverified_load_sessions=%s\n' "$blocks" "$late" "$load_misses"
test "$late" -eq 0 && test "$load_misses" -eq 0
