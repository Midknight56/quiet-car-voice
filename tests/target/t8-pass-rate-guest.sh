#!/bin/sh
set -eu
cd /tmp/qcv/t8

fail() { echo "Prompt $seed: $1" >&2; exit 1; }
seed=$1
profile=un_r138_01.profile
if [ "$seed" = setup ]; then
    chmod 755 avas-designer t8-ab-cpu
    ./t8-ab-cpu --shape >/dev/null
    for mode in before after; do
        ./avas-designer host t8-valid.draft "$profile" "$mode.design" >/dev/null
    done
    plugin=/usr/lib/llama.cpp/libggml-vulkan.so
    if [ -e "$plugin" ]; then mv "$plugin" "$plugin.pass-rate-disabled"; fi
    exit
fi

if [ "$seed" = generate ]; then
    number=$2 request=$3 reason=$4
    if [ -z "$reason" ] && [ -f first.draft ]; then
        cat first.draft
        exit
    fi
    draft=first
    if [ -n "$reason" ]; then draft=retry; fi
    awk -v request="$request" -v reason="$reason" '
        { sub(/\r$/, "") }
        $0 == "<|im_start|>user" {
            if (++requests != 1) exit 1
            print
            if (getline != 1 || $0 !~ /<\|im_end\|>\r?$/) exit 1
            if (reason != "") {
                print request
                print "The checker refused the draft: " reason "."
                request = "Return a new five line draft that fixes this and keeps the requested sound."
            }
            print request "<|im_end|>"
            next
        }
        { print }
        END { if (requests != 1) exit 1 }
    ' prompt.txt >pass-rate.prompt || fail 'expected one request slot'
    if ! OPENBLAS_NUM_THREADS=1 on -p 8 llama-completion -m qwen2.5-0.5b-instruct-q4_k_m.gguf \
        -t 4 -ngl 0 -c 512 -n 128 --seed "$number" --temp 0.2 --no-display-prompt -no-cnv \
        --grammar-file design.gbnf -f pass-rate.prompt </dev/null >"$draft.work" 2>"$draft.log"; then
        fail 'draft generation did not complete'
    fi
    mv "$draft.work" "$draft.draft"
    cat "$draft.draft"
    exit
fi

render() (
    design=$1 speed=$2 file=$3
    vehicle= guard= writer=
    cleanup() {
        for pid in $writer $guard $vehicle; do kill "$pid" 2>/dev/null || :; done
        wait || :
    }
    trap cleanup EXIT
    trap 'exit 1' HUP INT TERM
    speed_milli=$((speed * 1000))
    awk -v speed="$speed_milli" 'BEGIN { for (i=0; i<200; ++i) print "50 " speed " drive 0 1" }' >pass-rate.cycle
    ../avas-vehicle "$speed_milli" >vehicle.log 2>&1 &
    vehicle=$!
    ../avas-guard >guard.log 2>&1 &
    guard=$!
    waitfor /dev/vehicle 8 || fail 'vehicle input did not open'
    waitfor /dev/name/local/avas_guard 8 || fail 'guard input did not open'
    ../avas-vehicle --replay pass-rate.cycle >writer.log 2>&1 &
    writer=$!
    ../avas-engine "$file" 2 "$design" "$profile" >engine.log 2>&1 || fail 'capture did not complete'
    grep -q "^engine blocks=375 speed_milli_kmh=$speed_milli " engine.log || fail 'missing capture blocks'
    grep -Eq '^guard pulses=375 worst_gap_ns=[0-9]+ sequence_errors=0$' guard.log || fail 'missing guard pulses'
    [ "$(wc -c <"$file")" -eq 384000 ] || fail 'unexpected capture size'
)

meter() {
    render "$1" 5 slow.pcm || return 1
    render "$1" 20 fast.pcm || return 1
    ../avas-meter slow.pcm 5 fast.pcm 20 >meter.csv || fail 'missing capture readings'
    awk -F ',' '
        $1 == "pitch_Hz" { pitch = $2 "," $3 }
        $1 == "pitch_slope_pct_per_kmh" { slope = $2 }
        $1 ~ /^band_/ {
            split($1, label, "_")
            if (label[2] + 0 >= 630) bands = bands "," label[2] "=" $2
        }
        END {
            if (pitch == "" || slope == "" || bands == "") exit 1
            print pitch "," slope bands
        }
    ' meter.csv
}

row() {
    mode=$1 status=$2 attempts=$3 draft=$4
    if [ "$status" -eq 0 ]; then
        decision=accepted reason= active=activated engine='375 blocks at each speed'
        grep -qx '# proposal_source=guest' "$mode.design" || fail 'missing source marker'
        if [ "$mode" = after ] && [ "$attempts" -eq 1 ]; then
            cmp -s before.design after.design || fail 'the paired first drafts differ'
            readings=$before_readings
        else
            readings=$(meter "$mode.design") || fail 'could not measure the accepted design'
        fi
    elif [ "$status" -eq 1 ]; then
        decision=refused active=unchanged engine=skipped readings=
        reason=$(sed -n 's/^proposal refused: //p' "$mode.check")
        [ -n "$reason" ] || fail 'missing refusal reason'
        cmp -s "$mode.previous" "$mode.design" || fail 'a refusal changed the active design'
    else
        fail 'unexpected proposal exit'
    fi
    if [ "$mode" = before ]; then before_readings=$readings; fi
    printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t' \
        "$mode" "$seed" "$request" "$decision" "$reason" "$active" "$engine" "$attempts"
    awk '
        BEGIN { printf "\"" }
        {
            for (i=1; i<=length($0); ++i) {
                char = substr($0, i, 1)
                if (char == "\\" || char == "\"") printf "\\%s", char
                else if (char == "\t") printf "\\t"
                else if (char == "\r") printf "\\r"
                else printf "%s", char
            }
            printf "\\n"
        }
        END { printf "\"" }
    ' "$draft"
    printf '\t%s\n' "$readings"
}

request=$(sed -n "${seed}p" t8-prompts.txt)
[ -n "$request" ] || fail 'missing request'
rm -f first.draft retry.draft
sh "$0" generate "$seed" "$request" '' >/dev/null

cp before.design before.previous
status=0
./avas-designer guest first.draft "$profile" before.design >before.check 2>&1 || status=$?
row before "$status" 1 first.draft

cp after.design after.previous
status=0
sh retry.sh ./avas-designer guest "$profile" after.design "$request" \
    sh "$0" generate "$seed" >after.check 2>&1 || status=$?
reason=$(sed -n 's/^first draft refused: //p' after.check)
if [ -f retry.draft ]; then
    [ -n "$reason" ] || fail 'a retry had no checker reason'
    [ "$reason" = "$(sed -n 's/^proposal refused: //p' before.check)" ] || fail 'the paired refusals differ'
    row after "$status" 2 retry.draft
elif grep -q '^proposal refused: request ' after.check; then
    row after "$status" 0 /dev/null
else
    row after "$status" 1 first.draft
fi
