# Whole gate on a fresh guest at 4de1274

3 Dec 2026, 1:09 AM to 1:18 AM. Machine label qcv-gate. Built at 2566fd6; the later commits up to 4de1274 change only the film and the Devpost draft. T8 ran the short session (the default).

| Test | Checks | Result | Active guests before and after | Last line |
| --- | --- | --- | --- | --- |
| S0 | Vehicle, engine, capture and guard | PASS | 12 to 14 | S0 PASS |
| T1 | Pitch, levels, design and rules | PASS | 14 to 14 | make: Leaving directory '/mnt/d/Projects/qnx-entries/quiet-car-voice/tests/host' |
| T2 | Meter reference signals | PASS | 14 to 13 | PASS host and guest meter sheets within the stated tolerances |
| T3 | Vehicle updates and stale data | PASS | 14 to 13 | T3 PASS |
| T4 | Engine captures at speed | PASS | 12 to 13 | T4 PASS: pitch and band sheet |
| T5 | Guard takeover | PASS | 12 to 13 | T5 vehicle band PASS |
| T6 | Reverse, standstill and markets | PASS | 11 to 13 | T6 PASS: 12 captures and 2 studio sheets |
| T7 | Designer page to capture | PASS | 13 to 11 | [1203/011402.261872:WARNING:sandbox/policy/linux/sandbox_linux.cc:405] InitializeSandbox() called with multiple threads in process gpu-process. |
| T8 | Design from words under load (short session) | PASS | 10 to 9 | T8 remote exit=0 |
| T9 | Sound device pitches and guard takeover | PASS | 10 to 10 | T9 PASS |
| T10 | Guard follows the active engine profile | PASS | 9 to 11 | T10 PASS: the guard follows each engine session after the studio changes market |
Red: 0 of 11.
