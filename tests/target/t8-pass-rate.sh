#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."

prompts=tests/target/t8-prompts.txt
result=tests/target/t8-pass-rate.txt
scorer=tests/target/t8-follow.py
columns=$'seed\trequest\tdecision\treason\tactive design\tengine\tgeneration ms\tdraft'

verify() {
    local expected actual
    if [[ ! -s $1 ]]; then
        echo 'FAIL: missing 50 prompt results' >&2
        return 1
    fi
    awk -F '\t' -v columns="$columns" '
        function fail(message) { failed = 1; print "FAIL: " message > "/dev/stderr"; exit 1 }
        FILENAME == ARGV[1] {
            sub(/\r$/, "")
            if ($0 == "" || index($0, "\t")) fail("invalid prompt at line " FNR)
            prompt[FNR] = $0
            next
        }
        { sub(/\r$/, "") }
        FNR == 1 {
            if ($0 != columns) fail("wrong result header")
            next
        }
        FNR <= 51 {
            ++rows
            if (NF != 8 || $1 != rows || $2 != prompt[rows] ||
                $7 !~ /^[0-9]+([.][0-9]+)?$/ || $7 <= 0 || $8 == "")
                fail("invalid result for seed " rows)
            if ($3 == "accepted" && $4 == "" && $5 == "activated" && $6 == "375 blocks") ++accepted
            else if ($3 == "refused" && $4 != "" && $6 == "skipped") {
                ++refused
                ++reasons[$4]
                if ($5 == "changed") ++changed
                else if ($5 != "unchanged") fail("missing byte check for seed " rows)
            } else fail("missing checker or engine proof for seed " rows)
            next
        }
        FNR == 52 && $0 == "" { next }
        FNR == 53 && $0 == sprintf("accepted %d of 50", accepted) { ++totals; next }
        FNR == 54 && $0 == sprintf("refused %d of 50", refused) { ++totals; next }
        FNR == 55 && $0 == sprintf("refused drafts that changed the active design: %d", changed) {
            ++totals
            next
        }
        FNR >= 56 && /^distinct designs ignoring name: / { scoring = 1 }
        scoring { next }
        FNR >= 56 && NF == 2 && $1 in reasons && $2 == reasons[$1] && !reported[$1]++ { next }
        { fail("invalid total at result line " FNR) }
        END {
            if (failed) exit 1
            if (rows != 50 || length(prompt) != 50 || totals != 3) fail("missing 50 prompt results or totals")
            for (reason in reasons) if (!reported[reason]) fail("missing refusal total for " reason)
            if (changed) fail("a refused draft changed the active design")
        }
    ' "$prompts" "$1"
    expected=$(python3 "$scorer" "$1")
    actual=$(sed -n -e 's/\r$//' -e '/^distinct designs ignoring name: /,$p' "$1")
    if [[ $actual != "$expected" ]]; then
        echo 'FAIL: cue scores do not match the draft rows' >&2
        return 1
    fi
    echo 'PASS: 50 prompt results, engine loads, refusal checks and cue scores verified'
}

if [[ ${1:-} == --verify && $# == 1 ]]; then
    verify "$result"
    exit
fi

if [[ $# != 1 || ! $1 =~ ^quiet-car-voice-g4[0-9]$ ]]; then
    echo 'Usage: t8-pass-rate.sh quiet-car-voice-g4N | --verify' >&2
    exit 2
fi
: "${QNX_TARGET:?source ~/qnx800/qnxsdp-env.sh first}"
vm=$1
out=build/t8-pass-rate
mkdir -p "$out"
qvm() { bash tools/qvm "$@"; }
guest_count() { awk '$2 == "active" { count++ } END { print count+0 }'; }
guest_active() {
    awk -v name="$vm" '$1 == name && $2 == "active" { active=1 } END { exit !active }'
}
guests=$(qvm list)
if guest_active <<<"$guests"; then
    echo "A fresh machine is required. $vm is already active." >&2
    exit 1
fi
echo "Active guests on the PC before: $(guest_count <<<"$guests")"
owns_guest=0
finish() {
    local status=$? guests
    if (( owns_guest )); then qvm down "$vm" >/dev/null || status=1; fi
    guests=$(qvm list) || exit 1
    echo "Active guests on the PC after: $(guest_count <<<"$guests")"
    if (( owns_guest )) && guest_active <<<"$guests"; then
        echo "Could not stop $vm" >&2
        status=1
    fi
    exit "$status"
}
trap finish EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

awk '{ sub(/\r$/, ""); if ($0 == "" || index($0, "\t") || seen[$0]++) exit 1; print }
    END { if (NR != 50) exit 1 }' "$prompts" >"$out/t8-prompts.txt"
bash scripts/fetch-model.sh
while ! reply=$(qvm up "$vm" --mem 4G --cpus 4 2>&1); do
    case "$reply" in
        *'limit reached:'*|*' MB free '*|*'lock busy'*) echo 'Waiting for a free machine'; sleep 60 ;;
        *'did not answer ssh'*|*'stopped while booting'*)
            owns_guest=1
            echo 'The test machine did not become ready' >&2
            exit 1 ;;
        *) printf '%s\n' "$reply" >&2; exit 1 ;;
    esac
done
owns_guest=1
echo "Fresh guest: $vm (4 GB, 4 processors)"
bash scripts/deploy.sh "$vm"
env -u QCV_MODEL T8_PREPARE_ONLY=1 bash tests/target/t8.sh "$vm"
qvm put "$vm" "$out/t8-prompts.txt" tests/target/t8-pass-rate-guest.sh /tmp/qcv/t8/
qvm sudo "$vm" sh /tmp/qcv/t8/t8-pass-rate-guest.sh setup

rows=$out/rows.tsv
: >"$rows"
for ((seed=1; seed<=50; seed++)); do
    qvm sudo "$vm" sh /tmp/qcv/t8/t8-pass-rate-guest.sh "$seed" >>"$rows"
    echo "Recorded prompt $seed of 50"
done

report=$out/report.txt
{
    printf '%s\n' "$columns"
    cat "$rows"
    awk -F '\t' '
        $3 == "accepted" { ++accepted }
        $3 == "refused" { ++refused }
        $3 == "refused" && $5 == "changed" { ++changed }
        END {
            printf "\naccepted %d of 50\nrefused %d of 50\n", accepted, refused
            printf "refused drafts that changed the active design: %d\n", changed
        }' "$rows"
    awk -F '\t' '$3 == "refused" { ++reasons[$4] }
        END { for (reason in reasons) printf "%s\t%d\n", reason, reasons[reason] }' "$rows" | LC_ALL=C sort
} >"$report"
python3 "$scorer" "$report" >>"$report"
sed -n '53,/^distinct designs ignoring name: /p' "$report"
tail -n 1 "$report"
verify "$report"
cp "$report" "$result"
