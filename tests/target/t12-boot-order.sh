#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
vm=${1:?usage: t12-boot-order.sh MACHINE}
machine=(bash "$PWD/tools/qvm")
guest=("${machine[@]}" ssh "$vm")

fail() { printf 'T12 FAIL: %s\n' "$*" >&2; exit 1; }

log=/dev/shmem/avas-boot-order.log
expected=$'vehicle\nguard\nengine'
observed=
for ((attempt = 0; attempt < 10; attempt++)); do
    observed=$("${guest[@]}" "if [ -r $log ]; then cat $log; fi")
    [[ $observed == "$expected" ]] && break
    [[ -z $observed || $expected == "$observed"$'\n'* ]] || break
    sleep 1
done
[[ -n $observed ]] || fail 'no service launch log from this boot'
printf 'Boot log:\n%s\n' "$observed"
[[ $observed == "$expected" ]] || fail 'expected vehicle, guard, engine in that order'

"${guest[@]}" 'test -s /dev/shmem/avas-boot-engine.pcm' || fail 'engine capture is empty'

# The vehicle service inherits priority 60 while serving the engine's reads.
threads=$("${machine[@]}" sudo "$vm" 'pidin -F "%a %b %40n %p"')
for spec in vehicle:60 guard:62 engine:60; do
    service=${spec%:*}
    priority=${spec#*:}
    actual=$(awk -v path="/usr/bin/avas-$service" '
        $1 ~ /^[0-9]+$/ && $2 == 1 && ($3 == path || "/" $3 == path) && $4 ~ /^[0-9]+[a-z]$/ {
            print $4 + 0
        }
    ' <<< "$threads")
    [[ $actual == "$priority" ]] || fail "expected $service priority $priority, saw ${actual:-no process}"
    printf '%s priority %s\n' "$service" "$actual"
done
echo 'T12 PASS: service launch order and priorities'
