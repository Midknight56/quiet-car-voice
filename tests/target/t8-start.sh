#!/bin/sh
set -eu
cd /tmp/qcv/t8
trap '' HUP
if [ -f t8-run.pid ] && [ ! -f t8-run.status ] && kill -0 "$(cat t8-run.pid)" 2>/dev/null; then
    echo 'T8 load is already active' >&2
    exit 1
fi
rm -f t8-run.status
: >t8-run.log
(
    code=0
    sh ./t8-guest.sh "$1" || code=$?
    printf '%s\n' "$code" >t8-run.pending
    mv t8-run.pending t8-run.status
) </dev/null >>t8-run.log 2>&1 &
printf '%s\n' "$!" >t8-run.pid
