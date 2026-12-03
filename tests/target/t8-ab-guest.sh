#!/bin/sh
# Shared by both T8 runs.

sample_scheduler() {
    pidin -F '%a %b %p' >scheduler.log || return 1
    awk -v engine="$1" -v guard="$2" -v model="$3" '
        $1 == engine || $1 == guard || (model != "" && $1 == model) {
            if (NF != 3 || $2 !~ /^[0-9]+$/ || $3 !~ /^[0-9]+[fros]$/ || seen[$1,$2]++) {
                bad = 1; next
            }
            threads[$1]++
            list[$1] = list[$1] (list[$1] == "" ? "" : ",") $2 ":" $3
        }
        END {
            if (bad || !threads[engine] || !threads[guard] || (model != "" && !threads[model])) exit 1
            printf "engine_sched=%s guard_sched=%s model_threads=%d model_sched=%s\n",
                list[engine], list[guard], threads[model], (model == "" ? "none" : list[model])
        }
    ' scheduler.log
}

read_blocks() {
    awk -v expected="$1" -v setup="$2" '
        FILENAME == ARGV[1] {
            if (NF != 4 || $1 !~ /^[0-9]+$/ || $1 <= previous || $1 > expected ||
                $2 !~ /^[0-3]$/ || (setup == "B" && $2 != 0) ||
                $3 !~ /^[0-9]+$/ || $4 !~ /^[0-9]+$/ || $4 == 0) {
                bad = 1; next
            }
            previous = $1
            cpu[$2]++
            late++
            if ($3 > max_wake) max_wake = $3
            if ($4 > max_finish) max_finish = $4
            next
        }
        /^engine worst_wake_ns=[0-9]+$/ {
            split($2, value, "="); wake = value[2]+0; ++wake_reports; next
        }
        /^engine blocks=[0-9]+ speed_milli_kmh=5000 elapsed_ns=[0-9]+ late_blocks=[0-9]+ worst_late_ns=[0-9]+$/ {
            split($2, value, "="); blocks = value[2]+0
            split($5, value, "="); total = value[2]+0
            split($6, value, "="); finish = value[2]+0
            ++reports; next
        }
        { bad = 1 }
        END {
            if (bad || reports != 1 || wake_reports != 1 || blocks != expected ||
                total != late+0 || finish != max_finish+0 || wake < max_wake+0) exit 1
            printf "%d %.0f %.0f %d,%d,%d,%d\n", total, finish, wake, cpu[0], cpu[1], cpu[2], cpu[3]
        }
    ' late.blocks engine.log
}

print_late_blocks() {
    awk -v prefix="$1" -v setup="$2" -v session="$3" '
        { printf "%s case=%s session=%s late_block=%s cpu=%s wake_late_ns=%s finish_late_ns=%s\n",
            prefix, setup, session, $1, $2, $3, $4 }
    ' late.blocks
}
