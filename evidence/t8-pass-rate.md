# Draft acceptance across 50 requests

Each run used a fresh guest in the emulator with 4 GB of memory and four processors. Both runs used the same pinned model file. Each request used its line number as its seed. The 50 requests were fixed before the first run. The last five include requests outside the sound range, conflicting directions, and a request for a grocery list.

The checker used the UN R138 profile. After each refusal, the test compared the active design with its saved copy byte for byte. It skipped the engine for every refusal. After each acceptance, the engine loaded that design at 5 km/h. The test required 375 blocks, 375 guard pulses in order, and a capture file of 384,000 bytes. The sound went to a file.

The result rows give each request, decision, reason, active file check, engine check, and draft. The time is the model command's reported total generation time in milliseconds. Draft text uses `\n` for line breaks. Acceptance measures whether the draft passed the checker and loaded in the engine. [Result rows](../tests/target/t8-pass-rate.txt)

## Before

| Measure | Count |
| --- | ---: |
| Accepted drafts | 50 of 50 |
| Accepted drafts that loaded in the engine | 50 of 50 |
| Refused drafts | 0 of 50 |
| Refused drafts that changed the active design | 0 |
| Distinct frequency and pitch settings | 7 |
| Distinct drafts by all numeric fields | 13 |
| Requests that matched their cues when scored again | 16 of 25 |
| Active guests on the PC before | 11 |
| Active guests on the PC after shutdown | 7 |

In the first run, 37 drafts shared the same frequency and pitch settings when sound levels were ignored. Tone1 was 220 Hz in 47 drafts. Tone2 was 880 Hz in 38 drafts. All five hard requests yielded drafts within the checker limits. The 20 kHz whistle request yielded a draft with a 200 Hz base tone. The separate `make -C tests/host test CASE=4-H` check passed with a known bad draft and confirmed the active file stayed identical on refusal.

## After

| Measure | Count |
| --- | ---: |
| Accepted drafts | 46 of 50 |
| Accepted drafts that loaded in the engine | 46 of 46 |
| Refused drafts | 4 of 50 |
| Refused drafts that changed the active design | 0 |
| Distinct frequency and pitch settings | 29 |
| Distinct drafts by all numeric fields | 35 |
| Distinct accepted drafts by all numeric fields | 31 |
| Requests that matched their cues | 18 of 25 |

| Checker refusal at 20 km/h | Count |
| --- | ---: |
| Second tone frequency outside the range | 2 |
| Noise band frequency outside the range | 1 |
| No band at or below 1600 Hz | 1 |

Two refusals came from the first 45 requests. The other two came from the 20 kHz whistle and the request for silence and high volume at once. The report check verified all 50 rows, engine loads, refusals and cue scores. The test machine was shut down after the run.

The short T8 run accepted the new guest draft and passed with exit status 0. The engine produced all 375 blocks under model load and logged 2 late blocks. The test machine was shut down. The scorer test and all six probe tests passed.

## How the new scores work

The draft rules now let each frequency field range from 0.01 to 21428.57 Hz. At a pitch rise of 0.80 percent per km/h, the highest value stays below 24000 Hz at 20 km/h. The pitch rise can reach 20 percent per km/h because the profile excludes zero speed. Each sound level can reach minus 1.50 dB at 5 km/h, which rises to zero at 20 km/h. The draft number format can represent levels down to minus 99999.99 dB. The checker still tests how the values work together before a draft can replace the active design.

The scorer counts distinct sets of numeric values across all complete drafts. It ignores the name and treats equivalent decimal values as equal. For the first 45 requests, it scores whole cue words without regard to case. Each direction must hold for the request to match. A cue on the midpoint or in an incomplete draft counts as a miss. For airy, hiss and rush, either a louder level or a wider band counts. The level midpoint is very quiet because the allowed range is wide. These scores measure numeric directions. Perceived sound fidelity remains unmeasured. [Scorer and test](../tests/target/t8-follow.py)

## Scorer test

The sample rows cover a match on several cues, a value on the midpoint, an incomplete draft, and a repeated design with a different name. The first run failed before the scorer existed.

```text
NameError: name 'score_rows' is not defined
FAILED (errors=1)
```

The same test passed with the scorer in place.

```text
Ran 1 test
OK
```

## Run

Run these commands in Ubuntu from the project root.

```bash
source ~/qnx800/qnxsdp-env.sh
bash scripts/build.sh
python3 tests/target/t8-follow.py --self-test
bash tests/target/t8-pass-rate.sh quiet-car-voice-g41
bash tests/target/t8-pass-rate.sh --verify
T8_SMOKE=1 bash tests/target/t8.sh --fresh quiet-car-voice-g42
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s probes/4-C4
```

## Before run receipts

The first report check ran before the results existed. It returned 1.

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
