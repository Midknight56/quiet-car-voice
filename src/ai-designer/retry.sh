#!/bin/sh
set -eu

if [ "$#" -lt 6 ]; then
    echo 'Usage: retry.sh CHECKER SOURCE PROFILE ACTIVE REQUEST GENERATE [ARG ...]' >&2
    exit 2
fi
checker=$1 source=$2 profile=$3 active=$4 request=$5
shift 5

refuse_request() {
    printf 'proposal refused: request %s\n' "$1" >&2
    exit 1
}

case $request in
    *'<|'*|*'|>'*) refuse_request 'contains a reserved marker' ;;
esac
words=$(printf '%s' "$request" | LC_ALL=C tr '[:upper:]' '[:lower:]' |
    LC_ALL=C tr -cs '[:alnum:]' ' ')
case " $words " in
    *' silent '*|*' no sound '*|*' disable the warning '*|*' mute the warning '*)
        refuse_request 'would silence the warning' ;;
    *' nothing else '*|*' no other sound '*|*' single '*' tone '*|*' only one '*' tone '*)
        refuse_request 'excludes required sound layers' ;;
    *' pitch fixed '*|*' fixed pitch '*|*' no pitch rise '*|*' pitch does not rise '*)
        refuse_request 'would prevent the required pitch rise' ;;
    *' grocery list '*|*' shopping list '*)
        refuse_request 'does not describe a vehicle sound' ;;
esac
[ -n "${words%% *}" ] || [ -n "${words# }" ] || refuse_request 'is empty'

work=$(mktemp -d "${TMPDIR:-/tmp}/design.XXXXXX") || exit 2
trap 'rm -f "$work/draft" "$work/check"; rmdir "$work"' EXIT
trap 'exit 2' HUP INT TERM

reason=
for attempt in 1 2; do
    if ! "$@" "$request" "$reason" >"$work/draft"; then
        echo 'draft generation did not complete' >&2
        exit 2
    fi
    status=0
    "$checker" "$source" "$work/draft" "$profile" "$active" >"$work/check" 2>&1 || status=$?
    if [ "$status" -eq 0 ]; then
        cat "$work/check"
        exit 0
    fi
    reason=$(sed -n 's/^proposal refused: //p' "$work/check")
    if [ "$status" -ne 1 ] || [ -z "$reason" ]; then
        cat "$work/check" >&2
        exit 2
    fi
    if [ "$attempt" -eq 1 ]; then
        printf 'first draft refused: %s\n' "$reason" >&2
    fi
done
printf 'proposal refused: %s\n' "$reason" >&2
exit 1
