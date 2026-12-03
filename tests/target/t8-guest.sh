#!/bin/sh
set -eu
cd /tmp/qcv/t8
. ./t8-ab-guest.sh
chmod 755 avas-designer t8-ab-cpu t8-memload
mode=${1:-}
setup=A
audible_seconds=
case $mode in
    1) ;;
    1:[ABC]) setup=${mode#*:} ;;
    audible:2|audible:1800) audible_seconds=${mode#*:} ;;
    ab-prepare) ;;
    ab:[ABCDEF]) setup=${mode#*:} ;;
    *) exit 2 ;;
esac
plugin=/usr/lib/llama.cpp/libggml-vulkan.so
hidden=$plugin.t8-disabled
vehicle= guard= writer= engine= model_pid= model_launcher=
cleanup() {
    if [ -n "$model_launcher" ] && [ -z "$model_pid" ] && [ -s model.pid ]; then
        model_pid=$(cat model.pid)
    fi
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

model=qwen2.5-0.5b-instruct-q4_k_m.gguf
export OPENBLAS_NUM_THREADS=1
unset AVAS_RUNMASK AVAS_BLOCK_REPORT
if [ "$setup" = B ] || [ "$mode" = ab-prepare ]; then
    on -R 0xe sh -c : || fail 'model processor group must include processors 1, 2 and 3'
fi
./t8-ab-cpu --shape || fail 'this test needs four processors'
if [ -e "$plugin" ]; then mv "$plugin" "$hidden"; fi

prepare_design() {
    ./avas-designer host t8-valid.draft un_r138_01.profile active.design
    grep -qx '# proposal_source=host' active.design
    cp active.design previous.design
    if ./avas-designer host t8-invalid.draft un_r138_01.profile active.design >refusal.log 2>&1; then
        fail 'invalid proposal accepted'
    fi
    grep -q 'pitch rise' refusal.log
    cmp active.design previous.design
    echo 'T8 PASS: host source, checker refusal and active file preserved'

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
            pidin info | grep -i 'memory' || :
            echo 'T8 space under /tmp (df -k /tmp)'
            df -k /tmp || :
        } >&2
        exit "$status"
    fi
    ./avas-designer guest guest.draft un_r138_01.profile active.design
    grep -qx '# proposal_source=guest' active.design
    echo 'T8 PASS: guest model proposal checked. The CPU back end is used.'
}

tag=T8
session=
case $mode in
    ab-prepare)
        prepare_design
        awk 'BEGIN { for (i=0; i<120000; ++i) print "50 5000 drive 0 1" }' >load.cycle
        exit 0
        ;;
    ab:*)
        tag=T8-AB
        session=${2:-} active_guests=${3:-}
        case $session in ''|*[!0-9]*) exit 2 ;; esac
        case $active_guests in ''|*[!0-9]*) exit 2 ;; esac
        grep -qx '# proposal_source=guest' active.design
        ;;
    *) prepare_design ;;
esac

if [ "$setup" = B ]; then export AVAS_RUNMASK=0x1; fi

../avas-vehicle 5000 >vehicle.log 2>&1 &
vehicle=$!
output=load.pcm
if [ -n "$audible_seconds" ]; then
    output=pcm:pcmPreferredp
    set -- "$output" un_r138_01.profile
else
    set --
fi
../avas-guard "$@" >guard.log 2>guard-errors.log &
guard=$!
waitfor /dev/vehicle 8
waitfor /dev/name/local/avas_guard 8
if [ "$tag" = T8 ]; then
    awk 'BEGIN { for (i=0; i<120000; ++i) print "50 5000 drive 0 1" }' >load.cycle
fi
../avas-vehicle --replay load.cycle >writer.log 2>&1 &
writer=$!

start_model() {
    model_priority=8 model_threads=4
    case $setup in
        B) model_threads=3 ;;
        C) model_priority=1 ;;
        D) sleep 15; return ;;
    esac
    if [ "$setup" = F ]; then
        rm -f model.pid
        (exec on -p 8 sh -c 'echo "$$" >model.pid; exec ./t8-memload 4') </dev/null >model.log 2>&1 &
        model_launcher=$!
        sleep 15
        model_pid=$(cat model.pid) || fail 'memory load did not start'
        return
    fi
    mmap_flag=
    if [ "$setup" = E ]; then mmap_flag='-mmp 0'; fi
    set -- -p "$model_priority"
    if [ "$setup" = B ]; then set -- "$@" -R 0xe; fi
    rm -f model.pid
    (unset AVAS_RUNMASK; exec on "$@" sh -c 'echo "$$" >model.pid; exec llama-bench "$@"' \
        sh -m "$model" -t "$model_threads" -ngl 0 -p 512 -n 0 -r 100000 --poll 100 $mmap_flag) \
        </dev/null >model.log 2>&1 &
    model_launcher=$!
    sleep 15
    model_pid=$(cat model.pid) || fail 'model did not start; see model.log'
    case $model_pid in ''|*[!0-9]*) fail 'invalid model process ID' ;; esac
}
start_model

blocks=0 late=0 round=0 load_misses=0
run_session() {
    seconds=$1
    round=$((round + 1))
    if [ -n "$model_pid" ]; then
        ./t8-ab-cpu "$model_pid" "$model_priority" >cpu.before || fail "could not sample the model before session $round"
    fi
    AVAS_BLOCK_REPORT=late.blocks ../avas-engine "$output" "$seconds" active.design un_r138_01.profile >engine.log 2>engine-errors.log &
    engine=$!
    sleep 1
    scheduler=$(sample_scheduler "$engine" "$guard" "$model_pid") || {
        cat engine.log engine-errors.log guard-errors.log >&2
        fail "missing schedule readback for session $round"
    }
    wait "$engine" || { cat engine.log engine-errors.log guard-errors.log >&2; fail "engine did not finish session $round"; }
    engine=
    if [ -n "$model_pid" ]; then
        ./t8-ab-cpu "$model_pid" "$model_priority" >cpu.after || fail "could not sample the model after session $round"
    fi
    kill -0 "$writer" || fail "vehicle sample writer stopped during session $round"
    expected=$(((seconds * 48000 + 255) / 256))
    counts=$(read_blocks "$expected" "$setup") || fail "unexpected engine report for session $round"
    tail -n 1 guard.log | grep -Eq "^guard pulses=$expected worst_gap_ns=[0-9]+ sequence_errors=0$" ||
        fail "guard pulse count did not match session $round"
    if [ -z "$audible_seconds" ]; then
        test "$(wc -c <load.pcm)" -eq "$((expected * 1024))" || fail "capture size did not match session $round"
    else
        kill -0 "$guard" || { cat guard-errors.log >&2; fail 'guard left the session'; }
        awk '/^guard backup / { backup++ } /^guard restored$/ { restored++ }
            END { printf "T8 guard backup_starts=%d restorations=%d\n", backup, restored }' guard.log
        for stream in engine guard; do
            stats=$(awk '/^sound sink overruns=[0-9]+ underruns=[0-9]+$/ { stats=$0 }
                END { if (stats) print stats; else exit 1 }' "$stream-errors.log") || fail "missing $stream sound counts"
            printf 'T8 %s %s\n' "$stream" "$stats"
        done
    fi
    set -- $counts
    blocks=$((blocks + expected))
    late=$((late + $1))
    busy=none
    if [ -n "$model_pid" ]; then
        # Half a share below the full mask size still requires every allowed processor.
        busy=$(awk -v cpus="$model_threads" 'NR == FNR { begin[FNR] = $1; next }
            FNR == 1 { span = $1 - begin[1] }
            FNR == 2 && span > 0 { busy = ($1 - begin[2]) / span >= cpus - 0.5 }
            END { print busy ? cpus : "unverified" }' cpu.before cpu.after)
        if [ "$busy" != "$model_threads" ]; then load_misses=$((load_misses + 1)); fi
    fi
    session_number=${session:-$round}
    if [ "$tag" = T8-AB ]; then
        extra="active_guests=$active_guests"
    else
        extra="total_blocks=$blocks total_late=$late"
    fi
    printf '%s session=%s blocks=%s late_blocks=%s %s model_busy_cpus=%s case=%s worst_late_ns=%s late_by_cpu=%s %s\n' \
        "$tag" "$session_number" "$expected" "$1" "$extra" "$busy" "$setup" "$2" "$3" "$scheduler"
    if [ -z "$audible_seconds" ]; then print_late_blocks "$tag" "$setup" "$session_number"; fi
}

if [ "$tag" = T8-AB ]; then run_session 43; exit 0; fi
if [ -n "$audible_seconds" ]; then printf 'T8 recording session seconds=%s\n' "$audible_seconds"; fi
run_session "${audible_seconds:-2}"
test "$load_misses" -eq 0 || fail 'model load was unverified'
