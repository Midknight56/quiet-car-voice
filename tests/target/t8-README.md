# T8. Checked model proposals and engine load

Run in Ubuntu from the project root. Use a guest with 4 GB and four processors. The test script accepts the name of a guest that is already up.

```bash
set -euo pipefail
make -C tests/host test CASE=4-H
source ~/qnx800/qnxsdp-env.sh
bash scripts/build.sh
qvm up qcv-pkg-h --mem 4G --cpus 4
trap 'qvm down qcv-pkg-h' EXIT
bash scripts/deploy.sh qcv-pkg-h
T8_SMOKE=1 bash tests/target/t8.sh qcv-pkg-h
bash tests/target/t8.sh qcv-pkg-h
```

The whole gate gives T8 its own fresh guest with 4 GB and four processors. S0 through T7 use the shared guest with two processors. To use the same setup on its own, build first, then run `T8_SMOKE=1 bash tests/target/t8.sh --fresh qcv-pkg-h`. Use a guest name that is inactive. The runner deploys the build and shuts down the guest when it finishes. It reports the active guest counts around the test.

When model generation exits with an error, T8 prints the last 30 lines of `generation.log`, free memory and free space under `/tmp`. It keeps the model command’s exit code.

The host check covers draft translation, source labels, an unknown source, extra text, the raw model footer and Windows line endings. It renders a block from the accepted design and checks for a signal. It also checks that an invalid pitch rise leaves the active design alone. The target uses a valid host draft, refuses a weak pitch rise and compares the active file byte for byte. It then generates a fresh draft on the guest and checks it before passing it to the engine.

The CPU back end is used. The load is one model process with four threads. Its priority must read back as 8. For each session the test verifies that the model uses at least 3.5 processor shares in total. Three processors can supply at most three shares. This leaves at least half a share on every processor.

The engine takes a whole number of seconds per session. The test uses 104 sessions of 43 seconds and 21 sessions of 41 seconds to get exactly 1,000,000 blocks on one boot. The model stays active across the sessions. The test adds the late counts from the engine reports. Each report must match the planned count, the file size and the guard pulse count. The full test passes when every session verifies the load and the late count is zero.

The first host and target checks are in `t8-host-before.txt` and `t8-target-before.txt`. The passing host check is in `t8-host-after.txt`. The target smoke check is in `t8-smoke-after.txt`. It reports 375 blocks, zero late blocks and model load across four processors.

The first full attempt recorded 104,819 complete blocks before a launcher error ended collection. The engine recorded 4,290 late blocks. Ten sessions verified model load and recorded 1,524 late blocks out of 80,630. The remaining three sessions had unverified load. See `t8-load-interrupted.txt`.

The runner now writes the result on the guest and uses short connections to fetch it. The driver check in `t8-driver-test.sh` simulates one lost connection. Its saved failure and pass are in `t8-driver-before.txt` and `t8-driver-after.txt`.

Check 4 C3 suggests trying 512 frames in the engine. Its probe counted a wake more than one block past the deadline. T8 uses the current 256 frame engine and counts each write that finishes past its deadline.

## Measured result

The retry used one guest boot with `--keep` to reuse the installed model and packages. It ran the engine from `c1d7760`. The model stayed active through all 125 sessions. The test verified the four processor load in 95 sessions.

| Result | Sessions | Blocks | Late blocks |
| --- | ---: | ---: | ---: |
| Full run | 125 | 1,000,000 | 49,821 |
| Load verified | 95 | 758,485 | 11,732 |
| Load unverified | 30 | 241,515 | 38,089 |

All 125 rows reconcile with the final result in `t8-load-after.txt`. The command returned 1. The target was zero late blocks. Verification of four processor load for the full million remains open. The guest was shut down and the launcher listed it as `inactive`.

The checked design carries the source marker. Displaying that marker in the studio and changing engine timing belong to the studio and engine packages.
