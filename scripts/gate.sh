#!/bin/bash
# The entry's gate. Every planned test is listed; a test not built yet shows RED.
cd "$(dirname "$0")/.." || exit 1
source scripts/lib/gate-lib.sh
run_skeleton() (
    set -o pipefail
    bash tests/target/s0.sh "$1" | tee evidence/skeleton.txt
)
gate_begin "Quiet Car Voice"
gate_case S0 "Vehicle, engine, capture and guard" run_skeleton "${1:-qcv-gate}"
gate_todo T1 "Pitch, levels, design and rules"
gate_todo T2 "Meter reference signals"
gate_todo T3 "Vehicle updates and stale data"
gate_todo T4 "Engine captures at speed"
gate_todo T5 "Guard takeover"
gate_todo T6 "Reverse, standstill and markets"
gate_todo T7 "Designer page to capture"
gate_todo T8 "Design from words under load"
gate_end
