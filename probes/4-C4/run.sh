#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
ROOT=$(cd ../.. && pwd)

model_path=${MODEL_PATH:-work/qwen2.5-0.5b-instruct-q4_k_m.gguf}
model=${model_path##*/}
target=${1:?usage: bash run.sh host-or-guest-name [completion-path]}
completion=${2:-llama-completion}
remote='$HOME/quiet-car-c4'
mkdir -p "work/$target"

if [[ $target != host ]]; then
    bash "$ROOT/tools/qvm" ssh "$target" "mkdir -p $remote"
    bash "$ROOT/tools/qvm" put "$target" "$model_path" prompt.txt design.gbnf quiet-car-c4
fi

failed=0
for run in 1 2 3 4 5 low; do
    seed=$run
    priority=()
    if [[ $run == low ]]; then
        seed=6
        if [[ $target == host ]]; then
            priority=(nice -n 10)
        else
            priority=(on -p 8)
        fi
    fi
    path="work/$target/$run"
    args=(-t 4 -ngl 0 -c 512 -n 128 --seed "$seed" --temp 0.2 --no-display-prompt -no-cnv
        --grammar-file design.gbnf -f prompt.txt)
    if [[ $target == host ]]; then
        command=("${priority[@]}" "$completion" -m "$model_path" "${args[@]}")
    else
        command=(bash "$ROOT/tools/qvm" ssh "$target" "cd $remote && OPENBLAS_NUM_THREADS=1 ${priority[*]} $completion -m $model ${args[*]}")
    fi

    status=0
    /usr/bin/time -f '%e' -o "$path.seconds" timeout 60s "${command[@]}" \
        </dev/null >"$path.raw" 2>"$path.log" || status=$?
    valid=0
    python3 -B check_design.py "$path.raw" "$path.txt" || valid=$?
    printf 'run=%s wall_s=%s exit=%s\n' "$run" "$(tail -n 1 "$path.seconds")" "$status"
    rate=$(awk '/eval time/ && !/prompt eval time/ && /tokens per second/ {print}' "$path.log")
    printf '%s\n' "${rate:-generation rate unavailable}"
    if (( status != 0 || valid != 0 )) || [[ -z $rate ]] ||
        ! awk 'END { exit !($1 < 60) }' "$path.seconds"; then
        failed=1
    fi
done
exit "$failed"
