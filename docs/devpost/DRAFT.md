# Quiet Car Voice

A warning sound engine for quiet electric cars on QNX, with a guard that takes over in two sound blocks if the engine stops.
<!-- 124 characters -->

## Judging criteria at a glance

**Technological Implementation.** The sound engine runs as a real time process and sends a pulse to a separate guard after every block. The guard runs at a higher priority, and when the pulses stop while a warning is needed it plays a backup tone. It took over within the limit in all 1000 forced engine stops. [Check it](../../evidence/t5-quiet.txt)

**Design.** A studio page lets a sound designer change the car's speed, hear the warning, see which pitches it holds and export a sheet of checked and open rules. The market test passed with 12 captures. [Check it](../../evidence/t6-t7-lead-main.txt)

**Potential Impact.** The people who need this sound most are blind and visually impaired pedestrians. US regulators found quiet hybrids 1.18 times as likely as combustion engine cars to hit a pedestrian, mostly because people cannot hear them. The guard follows the market profile in use, so the backup tone plays only where a market requires sound. [Check it](../../evidence/problem-size.md)

**Innovation & AI Creativity.** Describe a sound in words and a small language model on the QNX guest writes a draft design. Plain code checks every draft against the market rules before it can play, and a refused draft leaves the current sound in place. A guest test accepted a model draft, then played 375 blocks while the model kept running. [Check it](../../evidence/4-H2.md)

## In short

A quiet electric car must make a warning sound at low speed so people nearby can hear it. Quiet Car Voice turns vehicle speed and gear into a warning that changes as the car moves, and a guard keeps a backup tone playing if the engine ever stops.

## What it does

The engine reads speed and gear from a vehicle signal device and plays the warning through the sound card. Its pitch rises with speed: 240, 252, 264 and 276 Hz at 5, 10, 15 and 20 km/h. [Pitch results](../../evidence/t4-lead-main.txt)

The studio page shows the speed, the pitches in the sound and the rules each market profile checks. A designer can pick a preset, change it and export a sheet. [Studio checks](../../evidence/t6-t7-lead-main.txt)

## How it was built

A QNX resource manager serves `/dev/vehicle` with whole time stamped records and refuses bad writes. [Vehicle source](../../src/vehicle/main.c)

The engine runs at real time priority and sends the guard a pulse after each block. The guard waits on those pulses and plays two backup tones when they stop while sound is required. [Engine source](../../src/engine/main.c) [Guard source](../../src/guard/main.c)

Market rules live in plain profile files. Only rules checked against their source drive the sound; the rest stay marked open. [UN profile](../../profiles/un_r138_01.profile) [US profile](../../profiles/us_fmvss_141.profile)

## Challenges

Engine timing was measured inside the QEMU emulator on a shared desktop PC. With the model running and the host quiet, 10 of 24,189 blocks were late; with no model, 11 of 24,189. Once the emulator had warmed up, every setup had 3 or 4 late blocks per 8,063. While other programs loaded the PC, late blocks rose to 1,247 of 96,756 with the model and 328 with no model, so real hardware is the next test. [Timing results](../../evidence/4-M.md)

Testing used QEMU guests with signal replay. No car or physical speaker was tested, and no legal certification is claimed. [Project limits](../../README.md#limits)

## What we learned

The guard needs to know when sound is required, not only when the engine is silent. Above the warning speed band silence is correct, so the engine marks each block, and the guard backs up only when sound was required. [Guard source](../../src/guard/main.c)

## What is next

We would run the engine and guard on automotive hardware with a real speaker and measure the sound level around a car.

## Built with

- QNX
- C
- QEMU
- llama.cpp
- HTML and JavaScript

## Codelab

A real time sound engine on QNX with a guard that takes over [`codelab/a-real-time-sound-engine-on-qnx-with-a-guard-that-takes-over/a-real-time-sound-engine-on-qnx-with-a-guard-that-takes-over.md`](../../codelab/a-real-time-sound-engine-on-qnx-with-a-guard-that-takes-over/a-real-time-sound-engine-on-qnx-with-a-guard-that-takes-over.md)

## Video guide

- 0:00 A fresh QNX guest starts the vehicle signals, guard and sound engine.
- 0:06.458 The studio reads the speed and previews the Soft glass sound.
- 0:09.417 Pick City hum in the studio.
- 0:11.458 The engine plays the saved design.
- 0:15.042 Raise the speed and hear the pitch rise.
- 0:27.500 Stop the engine while the warning sound is needed.
- 0:28.667 The guard takes over with two backup tones.
- 0:36.583 Describe the sound in words.
- 0:38.583 A small language model on the guest writes a five line draft.
- 0:47.333 The checker accepts the draft and saves the active design.
- 0:52.833 Hear the accepted design from the guest sound device.
- 0:57.125 The checker refuses the incomplete draft. The active design stays the same.
- 1:02.667 The sound and timing checks use this capture.
