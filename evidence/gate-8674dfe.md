# Whole gate at 8674dfe (3 Dec 2026, 3:07 AM to 3:16 AM)

Run with `bash scripts/gate.sh` on the QEMU emulator, sound driver a42d7f7, on a shared desktop PC with other projects' guests running. Every row starts its own fresh guest.

| Test | Checks | Result | Active guests before and after | Last line |
| --- | --- | --- | --- | --- |
| S0 | Vehicle, engine, capture and guard | PASS | 13 to 11 | S0 PASS |
| T1 | Pitch, levels, design and rules | PASS | 11 to 11 | make: Leaving directory '/mnt/d/Projects/qnx-entries/quiet-car-voice/tests/host' |
| T2 | Meter reference signals | PASS | 11 to 11 | PASS host and guest meter sheets within the stated tolerances |
| T3 | Vehicle updates and stale data | PASS | 11 to 11 | T3 PASS |
| T4 | Engine captures at speed | PASS | 10 to 11 | T4 PASS: pitch and band sheet |
| T5 | Guard takeover | PASS | 12 to 13 | T5 vehicle band PASS |
| T6 | Reverse, standstill and markets | PASS | 11 to 11 | T6 PASS: 12 captures and 2 studio sheets |
| T7 | Designer page to capture | PASS | 11 to 10 | browser log line |
| T8 | Design from words under load (short session) | PASS | 10 to 10 | T8 remote exit=0 |
| T9 | Sound device pitches and guard takeover | PASS | 8 to 10 | T9 PASS |
| T10 | Guard follows the active engine profile | PASS | 10 to 9 | T10 PASS: the guard follows each engine session after the studio changes market |

Red: 0 of 11.

Total: 11 of 11 rows PASS; active guests at the start and end of each row ranged from 8 to 13.
