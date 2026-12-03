# T8 warning continuity

Direct recording build commit `7d1f612ec5a0e42ebad356bbad7ba165b8cc9814`. Runner error handling commit `66655b258032a72133cc66ef4369287ffd51e68b`.

The vehicle stays in drive at 5 km/h. Setup A uses the loaded model on four processors. The engine and guard play through the same sound device. A private virtual output records the mix to a file without speakers. The recording uses 48,000 stereo frames per second. A frame is silent when both channels are zero.

The full check reads 86,400,000 frames from the first warning sound. This covers 1,800 seconds and 337,500 engine blocks. It counts runs longer than 512 silent frames, or two blocks. The limit is 10.67 ms. The pass target is zero gaps. A recording that ends within the warning window fails the check.

Run from the project folder with the build ready, a local sound server available, and `test_guest` set to an unused guest name. The run saves the recording and guest log under `build/t8/`.

```sh
bash tests/target/t8.sh --fresh "$test_guest"
```

## Check results

| Check | Result |
| --- | --- |
| First test run | Five failures before the checker existed. |
| Injected gap | The same short recording with 576 silent frames added gave one gap of 12 ms. The checker returned 1. |
| Checker tests | Five passed, including the two block limit and a clipped recording. |
| Short real recording at `b97940e` | 375 engine blocks and zero late blocks. Model load across four processors. Zero gaps. Longest silence 132 frames. |
| First minute of the direct recording | Zero gaps over 11,250 block durations. Longest silence 390 frames. |
| Host tests | 13 passed. |
| Runner with a missing final status | The first test hit the test timeout. The updated runner returned 1. The lost connection test also passed. |

```text
T8 RED: seconds=2 blocks=375 gaps=1 longest_silent_frames=576
T8 PASS: seconds=2 blocks=375 gaps=0 longest_silent_frames=132
T8 PASS: seconds=60 blocks=11250 gaps=0 longest_silent_frames=390
```

## Full run result

Both full attempts ended before 337,500 blocks. Our engine sound queue filled in each run. The direct recording went through the same sound device with one fewer layer of buffering. Its first minute passed. The full session gap count and final engine block count are unavailable.

| Attempt | Engine sound counts | Active guests before, at result and after cleanup |
| --- | --- | --- |
| First full attempt at `b97940e` | 1 queue overrun and 85 underruns. Exit 1. | 13, 13, 12 |
| Direct full attempt at `7d1f612` | 1 queue overrun and 1,209 underruns. | The run ended before it wrote a final status. The guest was shut down. |

The short check counted 14, 13 and 12 active guests. The test used one owned guest at a time. All five test guests were verified inactive at the end. The output file and run logs are under `build/t8/`. `playback-full.txt` and `playback-full-direct.txt` hold the full attempt logs.

The sound queue returns `EAGAIN` when full. The engine ends the session on that error. The queue is in `src/engine/sound_sink.c`. The T8 runner now returns an error and closes its guest when the guest reports an error but leaves no final status.

The goal of zero late engine blocks in one million is left for real hardware.
