# Whole gate at b6dc279 (4 Dec 2026, 12:52 AM to 1:02 AM)

Run with `bash scripts/gate.sh qcv-gate` on QEMU test machines, sound driver a42d7f7, in one timing lock hold. Active guests on the PC at the start: 0. Free PC memory at the start: 64 GB. A check
read free memory every 20 seconds and would have voided the run under 12 GB; it did not.

| Test | Checks | Result | Active guests before and after | Key line |
| --- | --- | --- | --- | --- |
| S0 | Vehicle, engine, capture and guard | PASS ([output](gate-b6dc279/S0.txt)) | 1 to 1 | S0 PASS |
| T1 | Pitch, levels, design and rules | PASS ([output](gate-b6dc279/T1.txt)) | 1 to 1 | 4-A PASS; 4-B PASS |
| T2 | Meter reference signals | PASS ([output](gate-b6dc279/T2.txt)) | 1 to 1 | PASS host and guest meter sheets within the stated tolerances |
| T3 | Vehicle updates and stale data | PASS ([output](gate-b6dc279/T3.txt)) | 1 to 1 | T3 PASS |
| T4 | Engine captures at speed | PASS ([output](gate-b6dc279/T4.txt)) | 1 to 1 | T4 PASS: pitch and band sheet |
| T5 | Guard takeover | PASS ([output](gate-b6dc279/T5.txt)) | 1 to 1 | T5 kills: completed=1000 seed=0x4f202612 worst gap=5658190 ns limit=10666666 ns |
| T6 | Reverse, standstill and markets | PASS ([output](gate-b6dc279/T6.txt)) | 1 to 1 | T6 PASS: 12 captures and 2 studio sheets |
| T7 | Designer page to capture | PASS ([output](gate-b6dc279/T7.txt)) | 1 to 1 | PASS guard takeover shown from backup file (last of 5 PASS lines) |
| T8 | Design from words and a 2 second warning under load | PASS ([output](gate-b6dc279/T8.txt)) | 1 to 1 | T8 PASS: seconds=2 blocks=375 gaps=0 longest_silent_frames=180 |
| T9 | Sound device pitches and guard takeover | PASS ([output](gate-b6dc279/T9.txt)) | 1 to 1 | engine sound sink overruns=0 underruns=0; guard sound sink overruns=0 underruns=0; T9 backup: 500 and 1000 Hz on both channels. Longest handover silence: 1 frames |
| T10 | Guard follows the active engine profile | PASS ([output](gate-b6dc279/T10.txt)) | 1 to 1 | T10 PASS: the guard follows each engine session after the studio changes market |
| T12 | Service start order at boot | PASS ([output](gate-b6dc279/T12.txt)) | 1 to 1 | T12 PASS: service launch order and priorities |

Red: 0 of 12.

Total: 12 of 12 rows PASS. The guest count column counts guests on the whole PC at the start and end of each row.

Which rows share a machine: the gate boots one fresh guest, qcv-gate, before the rows start. S0, T3, T4, T5, T6, T7
and T10 run on that same guest, one after another. T1 runs on the PC only. T2 runs on both: its host meter case on
the PC, then its guest meter check on qcv-gate. T8, T9 and T12 each boot their own fresh guest (qcv-gate-t8,
qcv-gate-t9 and qcv-gate-t12) while qcv-gate stays up. The outer counts of 1 before and after each row leave out that
extra guest, which comes and goes inside the row; T12's own output shows the PC count at 2 while it ran.

The runner prints each row's last output line unless a key line is set. For T7 that last line was a browser sandbox
warning, for T12 a guest count and for T1 a build tool line, so the table above gives their PASS lines from the row
output instead. T7 printed 5 PASS lines. T12 is the boot order check ([boot order test](t12-boot-order.md)). The T8 row uses the 2 second warning; the 30 minute run is
in [30 minute check](t8-audible.md).
