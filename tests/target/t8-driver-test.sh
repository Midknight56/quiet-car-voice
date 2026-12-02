#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p build
scratch=$(mktemp -d "$PWD/build/t8-driver.XXXXXX")
trap 'rm -rf -- "$scratch"' EXIT
export T8_DRIVER_TEST_DIR=$scratch
cat >"$scratch/qcc" <<'SH'
#!/bin/sh
exit 0
SH
cat >"$scratch/qvm" <<'SH'
#!/bin/sh
case "$1:$*" in
    sudo:*t8-guest.sh*) exit 255 ;;
    ssh:*t8-run.log*)
        if [ ! -e "$T8_DRIVER_TEST_DIR/first-poll" ]; then
            touch "$T8_DRIVER_TEST_DIR/first-poll"
            exit 255
        fi
        echo 'T8 test result from the guest log'
        echo 'T8 remote exit=0'
        ;;
esac
SH
chmod +x "$scratch/qvm" "$scratch/qcc"
if ! result=$(PATH="$scratch:$PATH" QNX_TARGET=testing T8_SMOKE=1 bash tests/target/t8.sh test-guest); then
    echo 'T8 driver RED: lost connection stopped the run'
    exit 1
fi
grep -qx 'T8 test result from the guest log' <<<"$result"
grep -qx 'T8 remote exit=0' <<<"$result"
echo 'T8 driver PASS: result recovered after a lost connection'
