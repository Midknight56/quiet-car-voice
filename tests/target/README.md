Tests that run on the QNX guest.

From the worktree root, source the kit and run the gate.

```bash
source ~/qnx800/qnxsdp-env.sh
bash scripts/gate.sh qcv-pkg-i
```

The gate builds and deploys once. It runs S0 and T1 through T8 and
stops the guest. Each log shows the active guest count before and after
the case. The summary and full logs are under `build/gate.*`.

T6 takes the name of an already deployed guest. It checks the studio
sheet and file captures for both presets. The studio switches profiles
during a capture. The next engine session uses the new profile. The
guard must write no backup sound during the tests above the speed limit.
The market sheets are in `presets/`. Sound stays in files.
