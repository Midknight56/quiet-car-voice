#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."

# Match command positions so messages that mention the commands stay readable.
shell_call="(^[[:space:]]*|[;&|(][[:space:]]*|trap[[:space:]]+'|[[:space:]](then|do|if|!)[[:space:]]+)([A-Za-z_][A-Za-z_0-9]*=[^[:space:]]+[[:space:]]+|(sudo|bash|command|exec|env|!)[[:space:]]+|timeout[[:space:]]+[^[:space:]]+[[:space:]]+)*['\"]?([^[:space:]'\"$]*/)?(qvm|systemctl)['\"]?([[:space:];&|)]|$)"
python_call="\[[[:space:]]*(['\"]timeout['\"],[[:space:]]*['\"][^'\"]+['\"],[[:space:]]*)?(['\"]bash['\"],[[:space:]]*)?['\"]([^'\"]*/)?(qvm|systemctl)['\"][[:space:]]*(,|\])"

paths=(scripts tests tools probes)
shell_status=0 python_status=0
grep -rnHE --include='*.sh' --exclude=check-qvm-path.sh "$shell_call" "${paths[@]}" || shell_status=$?
grep -rnHE --include='*.py' "$python_call" "${paths[@]}" || python_status=$?
(( shell_status <= 1 && python_status <= 1 )) || exit 2

if (( shell_status == 0 || python_status == 0 )); then
    echo 'QVM path RED: call the copy in tools/qvm and use it to check guests'
    exit 1
fi

# Saved test transcripts record where past runs took place.
host_path='/mnt/[dD]/|[dD]:\\'
path_status=0
grep -rIlE --exclude='*-before.txt' --exclude='*-after.txt' --exclude='*-pass.txt' \
    --exclude='*-red.txt' --exclude=gate-guest.txt \
    "$host_path" scripts tests || path_status=$?
case $path_status in
    0) echo 'Host path RED: use a repository path or an environment variable'; exit 1 ;;
    1) ;;
    *) exit 2 ;;
esac
echo 'Host path PASS'
echo 'QVM path PASS'
