# Quiet Car Voice

A warning sound engine for quiet electric cars on QNX, with a guard that took over within two sound blocks when the engine stopped, measured on a QEMU test machine.
<!-- 164 characters -->

## Judging criteria at a glance

**Technological Implementation.** The sound engine runs as a real time process and sends a pulse to a separate guard after every block. The guard runs at a higher priority, and when the pulses stop while a warning is needed it plays a backup tone. On QEMU test machines, in all 1000 forced engine stops, the guard's first backup block followed the engine's last block within the limit of two sound blocks, read from the time stamps of the written sound files. [Check it](../../evidence/t5-quiet.txt)

**Design.** A studio page serves the sound engineer who must get a design through a market check. It lets them change the car's speed, hear the warning, see which pitches it holds and export a sheet of checked and open rules. The market test passed with 12 captures. [Check it](../../evidence/t6-t7-run.txt)

**Potential Impact.** The people who need this sound most are blind and visually impaired pedestrians. If quiet hybrid and electric cars reach four percent of US registrations in one model year, US regulators expect 2,464 injuries to pedestrians and cyclists over the life of that fleet because the cars cannot be heard. Their rule asks for sound in reverse, when stopped and at low speed. The guard covers a stopped engine with a backup tone, and the studio serves the sound engineer who must get a design through a market check. [Check it](../../evidence/problem-size.md)

**Innovation & AI Creativity.** Describe a sound in words and a small language model on the QNX guest writes a draft design. Plain code checks every draft against the market rules before it can play, and a refused draft leaves the current sound in place. In a fixed test of 50 requests, 45 drafts passed the checker, all 5 unsafe requests were refused, and no refused draft reached the engine. [Check it](../../evidence/t8-pass-rate.md)

## In short

A quiet electric car must make a warning sound at low speed so people nearby can hear it. Quiet Car Voice turns vehicle speed and gear into a warning that changes as the car moves, and a guard keeps a backup tone playing if the engine ever stops.

## What it does

The engine reads speed and gear from a vehicle signal device and plays the warning through the sound card. Its pitch rises with speed: 240, 252, 264 and 276 Hz at 5, 10, 15 and 20 km/h. [Pitch results](../../evidence/t4-pitch-run.txt)

The studio page shows the speed, the pitches in the sound and the rules each market profile checks. A designer can pick a preset, change it and export a sheet. [Studio checks](../../evidence/t6-t7-run.txt)

## How it was built

A QNX resource manager serves `/dev/vehicle` with whole time stamped records and refuses bad writes. [Vehicle source](../../src/vehicle/main.c)

The engine runs at real time priority and sends the guard a pulse after each block. The guard waits on those pulses and plays two backup tones when they stop while sound is required. [Engine source](../../src/engine/main.c) [Guard source](../../src/guard/main.c)

Market rules live in plain profile files. Only rules checked against their source drive the sound; the rest stay marked open. [UN profile](../../profiles/un_r138_01.profile) [US profile](../../profiles/us_fmvss_141.profile)

To run it yourself, use Ubuntu 24.04 with QEMU 8.2 or later; we tested QEMU 8.2.2. The build guide goes from a fresh setup to the first check, the studio in a browser and the saved warning sound. [Build and run](../../BUILD.md)

## Challenges

We had to learn whether running the language model beside the sound engine would make the engine miss blocks. Inside QEMU test machines on a shared PC, missed blocks followed the load of the host PC, not the model: with the host quiet, the engine missed about as many blocks with the model as without it. The guard plays a backup tone if the engine's block pulses stop for two blocks; it does not cover a single late block. The engine's zero miss target is left for real hardware. [Emulator timing notes](../../evidence/4-M.md)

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

- 0:00 Soft glass plays at 5 km/h.
- 0:03.958 Pick City hum in the studio.
- 0:06 The engine plays the saved design.
- 0:09.875 Raise the speed and hear the pitch rise.
- 0:13.458 City hum keeps rising as the car speeds up.
- 0:22.042 Stop the engine while the warning sound is needed.
- 0:23.208 The guard takes over with two backup tones.
- 0:31.125 Describe the sound in words.
- 0:33.125 A small language model on the guest writes a five line draft.
- 0:41.875 The checker accepts the draft and saves the active design.
- 0:47.375 Hear the accepted design from the guest sound device.
- 0:51.667 The checker refuses the incomplete draft. The active design stays the same.
- 0:57.208 The sound and timing checks use this capture.
