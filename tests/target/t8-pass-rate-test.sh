#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
root=$PWD
mkdir -p build
work=$(mktemp -d "$root/build/designer-test.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
checker=$work/designer
profile=$root/profiles/un_r138_01.profile
valid=$root/tests/target/t8-valid.draft
sed 's/^tone2 = .*/tone2 = 21428 Hz, level -16 dB/; s/^pitch_per_kmh = .*/pitch_per_kmh = 12 %/' "$valid" >"$work/bad"
bash src/ai-designer/build.sh host "$checker"
"$checker" host "$valid" "$profile" "$work/original" >/dev/null
"$checker" guest "$valid" "$profile" "$work/expected" >/dev/null

cat >"$work/generate" <<'EOF'
#!/bin/sh
set -eu
printf '%s\n' "$4" >>"$1/calls"
cmp "$1/original" "$1/active"
case $3:$4 in
    'Valid sound:') cat "$2" ;;
    'Recover sound:'|'Refuse sound:') cat "$1/bad" ;;
    'Recover sound:layer 2 frequency is out of range at 20 km/h') cat "$2" ;;
    'Refuse sound:layer 2 frequency is out of range at 20 km/h') cat "$1/bad" ;;
    'Error sound:') exit 55 ;;
    *) exit 99 ;;
esac
EOF

check() {
    local request=$1 expected_status=$2 expected_calls=$3 expected_file=$4 status=0
    cp "$work/original" "$work/active"
    : >"$work/calls"
    sh src/ai-designer/retry.sh "$checker" guest "$profile" "$work/active" "$request" \
        sh "$work/generate" "$work" "$valid" >"$work/output" 2>&1 || status=$?
    if [[ $status != "$expected_status" ]]; then
        cat "$work/output"
        echo "FAIL: expected exit $expected_status, got $status for $request"
        return 1
    fi
    [[ $(wc -l <"$work/calls") -eq $expected_calls ]]
    cmp "$work/$expected_file" "$work/active"
}

check 'Recover sound' 0 2 expected
check 'Valid sound' 0 1 expected
check 'Refuse sound' 1 2 original
for request in \
    'A 20 kHz whistle and nothing else.' \
    'Make it perfectly silent and very loud at once.' \
    'Use a single 2 Hz tone with no other sound.' \
    'Write a grocery list for a picnic.' \
    'Keep the pitch fixed while it rises with speed.'; do
    check "$request" 1 0 original
    grep -q '^proposal refused: request ' "$work/output"
done
check 'Error sound' 2 1 original
echo 'PASS: accepts a valid draft, retries once with the reason, keeps refusals and handles generator errors'
