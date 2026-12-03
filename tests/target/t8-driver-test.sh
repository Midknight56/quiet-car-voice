#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p build
scratch=$(mktemp -d "$PWD/build/t8-driver.XXXXXX")
trap 'rm -rf -- "$scratch"' EXIT
export T8_DRIVER_TEST_DIR=$scratch
mkdir -p "$scratch"/{bin,tools,tests/target,src/ai-designer}
cp tests/target/t8.sh "$scratch/tests/target/"
cp src/ai-designer/build.sh "$scratch/src/ai-designer/"
cat >"$scratch/bin/qcc" <<'SH'
#!/bin/sh
exit 0
SH
cat >"$scratch/tools/qvm" <<'SH'
#!/bin/sh
case "$1:$*" in
    sudo:*t8-guest.sh*) exit 255 ;;
    ssh:*t8-run.log*)
        if [ "${T8_DRIVER_TEST_STUCK:-0}" = 1 ]; then
            echo 'T8 RED: engine did not finish session 1'
            exit 0
        fi
        if [ ! -e "$T8_DRIVER_TEST_DIR/first-poll" ]; then
            touch "$T8_DRIVER_TEST_DIR/first-poll"
            exit 255
        fi
        echo 'T8 test result from the guest log'
        echo 'T8 remote exit=0'
        ;;
esac
SH
chmod +x "$scratch/bin/qcc"
if ! result=$(PATH="$scratch/bin:$PATH" QNX_TARGET=testing bash "$scratch/tests/target/t8.sh" --smoke test-guest); then
    echo 'T8 driver RED: lost connection stopped the run'
    exit 1
fi
grep -qx 'T8 test result from the guest log' <<<"$result"
grep -qx 'T8 remote exit=0' <<<"$result"
echo 'T8 driver PASS: result recovered after a lost connection'

status=0
result=$(PATH="$scratch/bin:$PATH" QNX_TARGET=testing T8_DRIVER_TEST_STUCK=1 \
    timeout 6s bash "$scratch/tests/target/t8.sh" --smoke test-guest 2>&1) || status=$?
if [[ $status != 1 ]]; then
    echo "T8 driver RED: expected exit 1 after a reported error without a final status, got $status"
    exit 1
fi
grep -Fq 'T8 RED: engine did not finish session 1' <<<"$result"
echo 'T8 driver PASS: reported error returned even without a final status'
