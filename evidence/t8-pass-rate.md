# Draft acceptance and sound on 50 requests

The two paths used the same 50 requests and the same first draft for each request. The line number set the seed. The first path gave each draft to the checker once. The second path checked the request first. When the checker refused a draft, its reason went back to the model once. The same checker reviewed the replacement.

Both paths used one guest in the emulator with 4 GB of memory and four processors. The last five requests asked for an exclusive high whistle, silence and high volume together, a single very low tone, a grocery list, or a fixed pitch that rises. The request check looks for specific phrases.

| Measure | Before | After |
| --- | ---: | ---: |
| Accepted designs | 46 of 50 | 45 of 50 |
| Accepted from the first 45 requests | 43 of 45 | 45 of 45 |
| Refused requests | 4 of 50 | 5 of 50 |
| Refused from the last 5 requests | 2 of 5 | 5 of 5 |
| First refusals sent back to the model | 0 | 2 |
| Designs accepted on retry | 0 | 2 |
| Requests refused before generation | 0 | 5 |
| Refusals that changed the active file | 0 | 0 |
| Draft cue matches | 18 of 25 | 18 of 25 |
| Measured cue matches | 10 of 25 | 10 of 25 |
| Scored requests with a sound to measure | 25 of 25 | 25 of 25 |

Requests 20 and 28 passed after one retry. The first draft for request 20 had a second tone outside the allowed range at 20 km/h. The first draft for request 28 had no band at or below 1600 Hz at that speed. The request check refused all five boundary cases before asking the model for a draft on the second path. [Before rows](../tests/target/t8-pass-rate-before.txt) [After rows](../tests/target/t8-pass-rate-after.txt)

The previous run, with one check per request, reported 46 acceptances, 35 distinct drafts and 18 draft cue matches. The paired rerun uses the same first draft on both paths and records sound readings for each accepted design. [Previous result](../tests/target/t8-pass-rate.txt)

## Cue rules

The scorer found whole cue words in the first 45 requests. It scored a request as a match when each cue it contained passed. Requests with a cue and no accepted sound count as misses in the measured column. The draft column uses the same numeric direction rules as the previous report, including complete drafts that the checker refused. [Scorer and tests](../tests/target/t8-follow.py)

| Cue words | Rule for the sound capture |
| --- | --- |
| Low, deep, warm | The strongest clear pitch at 5 km/h is below 500 Hz. |
| Bright, glass, glassy, silver, whistle | At least one band from 3150 to 20000 Hz reaches minus 35 dBFS at 5 km/h. |
| Airy, hiss, rush | Three adjacent bands from 630 to 5000 Hz each reach minus 42 dBFS at 5 km/h. |
| Calm | The strongest clear pitch rises by more than zero and less than 2 percent of its starting value per km/h. |
| Eager | The strongest clear pitch rises by at least 4 percent of its starting value per km/h. |

Hz is cycles per second. dBFS is decibels relative to a full scale sine wave. A band is a range of frequencies. The airy rule measures spread across bands, which can include tones. The pitch rise uses the readings at 5 and 20 km/h. It needs a clear pitch at both speeds. The scores describe the digital sound. Speaker output and listener preference require separate tests.

## Capture and checks

Each accepted design produced a two second stereo capture at each speed. Each capture held 375 audio blocks and 384,000 bytes. The guard recorded all 375 pulses in order. The meter read the closed files. When both paths accepted the same first draft, the paired check compared the approved design files byte for byte and reused the readings from that pair. A refused draft had to leave the active design byte for byte unchanged.

The retry test covers a valid first draft, an out of range draft fixed on the second try, two refusals, the five unsupported requests, and a generator error. The scorer tests cue directions from sample meter readings and checks that draft scores still use whole words. [First test run](../tests/target/t8-pass-rate-red.txt) [Passing tests](../tests/target/t8-pass-rate-pass.txt)

| Guest count | Active |
| --- | ---: |
| Before boot | 12 |
| Before the paired run | 13 |
| After the paired run | 12 |
| After shutdown | 11 |

Run the saved result check from the project root. To repeat the paired run, source the installed kit, build the guest programs, and pass an unused test machine from the assigned range.

```bash
bash tests/target/t8-pass-rate.sh --verify
source ~/qnx800/qnxsdp-env.sh
bash scripts/build.sh
bash tests/target/t8-pass-rate.sh "$test_guest"
```
