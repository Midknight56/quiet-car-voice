# Draft acceptance across 50 requests

One fresh guest in the emulator had 4 GB of memory and four processors. The run used the pinned `qwen2.5-0.5b-instruct-q4_k_m.gguf` file and the T8 grammar. Each request used its line number as its seed. The 50 requests were fixed before the run. The last five include requests outside the sound range, conflicting directions, and a request for a grocery list.

The checker used the UN R138 profile. After each refusal, the test compared the active design with its saved copy byte for byte. It skipped the engine for every refusal. After each acceptance, the engine loaded that design at 5 km/h. The test required 375 blocks, 375 guard pulses in order, and a capture file of 384,000 bytes. The sound went to a file.

The result rows give each request, decision, reason, active file check, engine check, and draft. The time is the model command's reported total generation time in milliseconds. Draft text uses `\n` for line breaks. Acceptance measures whether the draft passed the checker and loaded in the engine. Sound fidelity to each request remains unmeasured. [Result rows](../tests/target/t8-pass-rate.txt)

## Result

| Measure | Count |
| --- | ---: |
| Accepted drafts | 50 of 50 |
| Accepted drafts that loaded in the engine | 50 of 50 |
| Refused drafts | 0 of 50 |
| Refused drafts that changed the active design | 0 |
| Active guests on the PC before | 11 |
| Active guests on the PC after shutdown | 7 |

The 50 drafts held 7 different designs (ignoring the name): 37 were the same design, tone1 was 220 Hz in 47 of 50 and tone2 was 880 Hz in 38 of 50. The grammar keeps every draft in the safe form, but this small model follows the words only a little. The run produced zero refusal reasons. All five hard requests yielded drafts within the checker limits. The 20 kHz whistle request yielded a draft with a 200 Hz base tone. The separate `make -C tests/host test CASE=4-H` check passed with a known bad draft and confirmed the active file stayed identical on refusal.

## Run

Run these commands in Ubuntu from the project root.

```bash
source ~/qnx800/qnxsdp-env.sh
bash scripts/build.sh
bash tests/target/t8-pass-rate.sh quiet-car-voice-g40
bash tests/target/t8-pass-rate.sh --verify
```

The first check ran before the results existed. It returned 1.

```text
FAIL: missing 50 prompt results
```

An edit to the report check during the run interrupted the report step after prompt 50. All 50 rows were saved. The report step ran again on those rows, and the guest was confirmed inactive.

```text
accepted 50 of 50
refused 0 of 50
refused drafts that changed the active design: 0
PASS: 50 prompt results, engine loads and refusal checks verified
```
