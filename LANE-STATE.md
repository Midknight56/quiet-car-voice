
## Checkpoint 3:00 AM, 3 Dec
- DONE: receipt rule (0 misses); sound driver pin moved to 8a26a7c (fixes a cut off playback end; clean fetch is
  byte equal to _shared/sound). The gate at 4de1274 ran on a42d7f7, so a whole gate on 8a26a7c is OWED.
- NOT STARTED, waiting for a machine: saved demo run (evidence/demo-run.txt, README "Try it" link), then the whole
  gate on a fresh boot, then "entry 4 ready for judging" to the lead.

## 3:20 AM, 3 Dec
- Driver pin back to a42d7f7: 8a26a7c has a rare prepare error with the mixer off (found by another project; fix 5-V2 running). a42d7f7 passed the 4de1274 gate. Saved demo run done (evidence/demo-run.txt). Whole gate on this commit running next.

## 3:20 AM, 3 Dec: READY FOR JUDGING (reported to the lead)
- Whole gate on 8674dfe: 11 of 11 PASS, 8 to 13 guests (evidence/gate-8674dfe.md). Receipts, Devpost check and presubmit 4 PASS. HEAD b15d5a7.
- Open for this entry: only what round 3 judges return.
