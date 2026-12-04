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

In those attempts, the sound queue returned `EAGAIN` when full. The engine ended the session on that error. The T8 runner returns an error and closes its guest when the guest reports an error but leaves no final status.

The goal of zero late engine blocks in one million is left for real hardware.

## Full queue regression

The engine keeps eight blocks waiting, with one separate block in the writer. When the queue fills, the next block replaces the oldest waiting block. The writer can finish the block it holds even if the device stalls. Each replacement adds one overrun and one drop. The summary gives the highest queue depth and the producer and writer block counts. Each overrun gives its elapsed time from the first submitted block.

A deeper queue would add delay before the warning reflects a speed change. Waiting for room would tie the warning loop and its guard pulses to the device. Replacing a waiting block keeps the queue bounded and lets the engine continue sending pulses.

The host test holds the first device write and sends 12 numbered blocks. Before the fix, the session stopped at block 9 with `Resource temporarily unavailable`. After the fix, the session reached block 12 with three reported drops. The writer played blocks 1 and 5 through 12 in order. The test also checked short writes, underrun recovery, and drain. The full host suite passed all 13 cases.

```text
4-K RED
cases=1 red=1
4-K PASS
cases=13 red=0
```

The first guest run in this round used binaries from before the fix. It stopped with one engine overrun and 940 engine underruns. The old engine did not replace any queued block. There were 10 active guests before boot, 11 before the test, 9 at the result, and 8 after cleanup. The queue depth and overrun time were unavailable in that build. Both sound programs were rebuilt before the next run.

## Full run with the queue fix

Setup A ran the full 30 minutes on `quiet-car-voice-g73`. The engine finished all 337,500 blocks, and the guest test returned 0. The recording check covered all 86,400,000 frames and found two gaps. Its target is zero. The runner returned 1 for the gap count.

There were 8 active guests and 29,077 MiB of free PC memory before boot. There were 10 active guests before the test and 11 when it ended. The 35 PC samples during the run ranged from 6 to 13 active guests. This range applies to all times and rates below. The runner counted 11 active guests after it shut down the test guest. A later check found 8 active guests and confirmed that both guests used in this round were inactive.

| Stream | Final blocks submitted | Writes completed | Highest queue depth | Drops | Overruns | Underruns |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Engine | 337,500 | 337,423 | 8 | 77 | 77 | 6,723 |
| Guard | Unavailable at shutdown | Unavailable at shutdown | Unavailable at shutdown | 0 | 0 | 176 |

The producer submitted 187.500 blocks per second. The writer completed 187.457 blocks per second. Each rate uses the interval between the first and last event of its own kind on the same guest clock. During the first burst, the engine submitted 54 more blocks while the writer completed 45 more. The rates in that interval were 199.428 and 166.190 blocks per second. During the last burst, the rates were 186.775 and 135.018. The queue filled when the writer fell behind in these bursts.

| Overrun window in seconds from the first engine block | Dropped blocks |
| --- | ---: |
| 18.093 to 18.364 | 10 |
| 822.017 to 822.299 | 6 |
| 1042.004 to 1043.089 | 21 |
| 1044.378 to 1044.490 | 2 |
| 1374.156 to 1375.142 | 8 |
| 1377.482 | 1 |
| 1651.004 to 1651.284 | 5 |
| 1652.583 to 1653.027 | 24 |

| Gap start after the first recorded warning frame | Silent frames | Length |
| --- | ---: | ---: |
| 00:17.980 | 2,811 | 58.563 ms |
| 27:33.005 | 1,086 | 22.625 ms |

```text
T8 remote exit=0
T8 RED: seconds=1800 blocks=337500 gaps=2 longest_silent_frames=2811
```

The recording is `build/t8/audible.QGxwFz/out.wav`. The full runner output, exact gap positions, all 77 overrun times, and the active guest samples are in `build/t8/queue-quiet-car-voice-g73/`.

## 2 second gate check: recording setup change after failures

The 30 minute run above used the session sound server. Later on 3 Dec that server refused connections, so T8 now
starts a private sound server (`tools/local-sound-server.sh`). With it, the 2 second gate check failed three times:

| Time (PC clock) | Active guests | Result |
| --- | ---: | --- |
| 5:40 AM | 10 | RED: model load was unverified (the load check needs 3.5 of 4 guest processors busy by the guest clock) |
| 5:44 AM | 12 | RED: gaps=1 longest_silent_frames=86192 |
| 6:41 AM gate | 8 | RED: gaps=1 longest_silent_frames=86194 |

The guest reported 375 blocks and 0 late blocks in each of the two silence runs. The recording held 9,749 sound frames
of the 96,000 a 2 second warning makes. So the sound was lost after the guest, in the recording setup.

Host test with no guest: play 96,000 frames of a 440 Hz tone into a null sink (a sound output that goes nowhere) that
was loaded while the server ran, and record its monitor. The server reported that sink at "configured 2000000 usec"
latency.

| Recorder | Tone frames kept of 96,000 |
| --- | ---: |
| `parec` as T8 used it | 48,191 to 50,452 over 11 tries, with server options changed between tries |
| `parec --latency-msec=20` | 94,882 |
| Control: sink loaded at server start, as the driver capture test does | 95,420 to 95,499 |

T8 now records with `parec --latency-msec=20`. The gap limit (2 blocks of 256 frames) did not change. The red runs
above stay in the record; results with the new recorder follow below.

## Results with the new recorder, 3 Dec 2026

Three T8 runs in a row on guest quiet-car-voice-g76, inside the shared timing lock, from 11:37 AM. The lock started
with 7 active guests on the PC and 38 GB free.

| Run | Active guests at the end | Late blocks in the guest | Guard backup starts / restorations | Gaps | Longest silent frames | Result |
| --- | ---: | ---: | --- | ---: | ---: | --- |
| 1 | 6 | 0 | 1 / 0 | 0 | 180 | PASS ([run-1.txt](t8-fix/run-1.txt)) |
| 2 | 7 | 2 (worst 6.009 ms late) | 2 / 1 | 1 | 636 | RED ([run-2.txt](t8-fix/run-2.txt)) |
| 3 | 7 | 0 | 1 / 0 | 0 | 180 | PASS ([run-3.txt](t8-fix/run-3.txt)) |

2 of 3 passed. The red run stays counted. Its 636 silent frames are over the 512 frame limit. In that run the guest
itself logged 2 late blocks and one guard restoration, so the gap came from the product side, not from the recorder.


## 30 minutes with the new recorder, 3 Dec 2026

Setup A ran the full 30 minutes on QEMU test machines on main commit b967984, guest quiet-car-voice-g80, inside one
timing lock hold from 11:09 PM. The PC had 0 active guests and 72 GB free at the start, 1 guest before the test and
3 at the end. A check read free memory every 20 seconds and would have voided the run under 12 GB. It did not.

| Engine blocks | Late blocks in the guest | Guard backup starts / restorations | Engine underruns | Gaps | Longest silent frames | Result |
| ---: | ---: | --- | ---: | ---: | ---: | --- |
| 337,500 | 1 (1.823 ms late) | 5 / 4 | 28,124 | 0 | 269 (5.6 ms) | PASS ([log](t8-4i/control/t8-30min.txt)) |

An engine underrun means a device write found no sound queued; the engine then restarts the output at once. The
28,124 underruns were short: the recording check found no silence longer than 269 frames (5.6 ms), and it counts a
gap only above 512 frames (10.7 ms at 48,000 frames a second). The guard's 5 backup starts were for longer stalls,
not for underruns. The underrun lines are in [engine-errors.log](t8-4i/control/engine-errors.log).

Two earlier tries of this run that evening were voided for low PC memory and count for nothing. They and a branch
with a larger engine buffer are in [the buffer check](t8-4i.md). That branch did not merge.

