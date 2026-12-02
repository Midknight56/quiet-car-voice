#!/usr/bin/env bash
set -e -o pipefail

# Run from WSL with a named guest already up. Keep executables in WSL.
probe_dir="$(cd "$(dirname "$0")" && pwd)"
ROOT=$(cd "$probe_dir/../.." && pwd)
guest="$1"
build_dir="$2"
mode="${3:-sleep}"

set +u
source "$HOME/qnx800/qnxsdp-env.sh" >/dev/null
set -u
mkdir -p "$build_dir"
cd "$build_dir"

for program in blockloop cpuhog; do
    if [[ ! -f "$probe_dir/$program.c" ]]; then
        echo "FAIL: missing $program.c" >&2
        exit 1
    fi
    qcc -Vgcc_ntox86_64 -std=c11 -O2 -Wall -Wextra -Werror -o "$program" "$probe_dir/$program.c" -lm
done

echo 'PASS: both programs built for x86_64'

render=blockloop
if [[ "$mode" == pulse ]]; then
    render=blockloop-pulse
    qcc -Vgcc_ntox86_64 -std=c11 -O2 -Wall -Wextra -Werror -DBLOCKLOOP_PULSE \
        -o "$render" "$probe_dir/blockloop.c" -lm
    if ! readelf -Ws "$render" | awk '/ MsgReceivePulse$/ { found = 1 } END { exit !found }'; then
        echo 'FAIL: pulse build did not link MsgReceivePulse' >&2
        exit 1
    fi
fi

bash "$ROOT/tools/qvm" ssh "$guest" "mkdir -p /tmp/check4c3"
bash "$ROOT/tools/qvm" put "$guest" "$build_dir/$render" "$build_dir/cpuhog" "$probe_dir/run-case.sh" /tmp/check4c3/
bash "$ROOT/tools/qvm" ssh "$guest" "chmod 755 /tmp/check4c3/$render /tmp/check4c3/cpuhog"

for invalid in '-n 0' '-n -1' '-b 128' '-p 0' '-n 18446744073709551616'; do
    if bash "$ROOT/tools/qvm" sudo "$guest" "/tmp/check4c3/$render $invalid" > invalid.log 2>&1; then
        echo "FAIL: accepted $invalid" >&2
        exit 1
    fi
    if ! grep -q '^usage: blockloop' invalid.log; then
        cat invalid.log >&2
        echo "FAIL: wrong error for $invalid" >&2
        exit 1
    fi
done
echo 'PASS: invalid block counts, sizes and priorities rejected'

for size in 256 512; do
    output="$(bash "$ROOT/tools/qvm" sudo "$guest" "/tmp/check4c3/$render -n 80 -b $size -p 60" | tr -d '\r')"
    printf '%s\n' "$output"
    awk -v want_size="$size" -v mode="$mode" '
        /^PULSE interval_ns=[0-9]+$/ { pulses++ }
        /^RESULT / {
            runs++
            for (i = 2; i <= NF; ++i) {
                split($i, bits, "=")
                result[bits[1]] = bits[2]
            }
        }
        /^HIST / {
            hist++
            for (i = 2; i <= NF; ++i) {
                split($i, bits, "=")
                if (bits[2] !~ /^[0-9]+$/) bad = 1
                bins++
                total += bits[2]
                buckets[bits[1]] = bits[2]
            }
        }
        END {
            if (runs != 1 || hist != 1 || bad || bins != 6 || total != 80 ||
                pulses != (mode == "pulse") ||
                result["blocks"] != "80" || result["block_size"] != want_size ||
                result["fifo_priority"] != "60" || result["locked"] != "yes" ||
                result["worst_us"] !~ /^[0-9]+$/ ||
                result["late"] !~ /^[0-9]+$/ || result["late"] + 0 != buckets["le_2period"] + buckets["gt_2period"] ||
                result["checksum"] !~ /^-?[0-9]+$/ || result["checksum"] + 0 == 0) exit 1
        }
    ' <<< "$output"
    echo "PASS: size $size rendered 80 blocks and counted all wakes"
done
