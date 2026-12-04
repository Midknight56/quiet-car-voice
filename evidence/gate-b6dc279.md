# Whole gate at b6dc279 (4 Dec 2026, 12:52 AM to 1:02 AM)

Run with `bash scripts/gate.sh qcv-gate` on QEMU test machines, sound driver a42d7f7, in one timing lock hold. Every
row starts its own fresh guest. Active guests on the PC at the start: 0. Free PC memory at the start: 64 GB. A check
read free memory every 20 seconds and would have voided the run under 12 GB; it did not.

| Test | Checks | Result | Active guests before and after | Key line |
| --- | --- | --- | --- | --- |
| S0 | Vehicle, engine, capture and guard | PASS | 1 to 1 | S0 PASS |
| T1 | Pitch, levels, design and rules | PASS | 1 to 1 | make: Leaving directory '/mnt/d/Projects/qnx-entries/quiet-car-voice/tests/host' |
| T2 | Meter reference signals | PASS | 1 to 1 | PASS host and guest meter sheets within the stated tolerances |
| T3 | Vehicle updates and stale data | PASS | 1 to 1 | T3 PASS |
| T4 | Engine captures at speed | PASS | 1 to 1 | T4 PASS: pitch and band sheet |
| T5 | Guard takeover | PASS | 1 to 1 | T5 kills: completed=1000 seed=0x4f202612 worst gap=5658190 ns limit=10666666 ns |
| T6 | Reverse, standstill and markets | PASS | 1 to 1 | T6 PASS: 12 captures and 2 studio sheets |
| T7 | Designer page to capture | PASS | 1 to 1 | [1204/005649.958613:WARNING:sandbox/policy/linux/sandbox_linux.cc:405] InitializeSandbox() called with multiple threads in process gpu-process. |
| T8 | Design from words and a 2 second warning under load | PASS | 1 to 1 | T8 PASS: seconds=2 blocks=375 gaps=0 longest_silent_frames=180 |
| T9 | Sound device pitches and guard takeover | PASS | 1 to 1 | engine sound sink overruns=0 underruns=0; guard sound sink overruns=0 underruns=0; T9 backup: 500 and 1000 Hz on both channels. Longest handover silence: 1 frames |
| T10 | Guard follows the active engine profile | PASS | 1 to 1 | T10 PASS: the guard follows each engine session after the studio changes market |
| T12 | Service start order at boot | PASS | 1 to 1 | Active guests after check: 2 |

Red: 0 of 12.

Total: 12 of 12 rows PASS; active guests at the start and end of each row were 1 (the row's own guest).

The T7 key line is the last line its browser printed, a sandbox warning; the row's own checks passed. T12 is the
boot order check ([boot order test](t12-boot-order.md)). The T8 row uses the 2 second warning; the 30 minute run is
in [30 minute check](t8-audible.md).
