#!/bin/bash
set -euo pipefail
[[ $# == 2 ]] || { echo 'Usage: build.sh host|qnx OUTPUT' >&2; exit 2; }
case $1 in
    host) cc=(gcc) ;;
    qnx) cc=(qcc -Vgcc_ntox86_64) ;;
    *) exit 2 ;;
esac
root=$(cd "$(dirname "$0")/../.." && pwd)
"${cc[@]}" -std=c11 -Wall -Wextra -Werror -O2 -I"$root/include" -I"$root/src/dsp" \
    "$root"/src/ai-designer/{cli,designer}.c "$root"/src/dsp/{design,check}.c -lm -o "$2"
