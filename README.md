# Quiet Car Voice

## Judging criteria at a glance

**Technological Implementation**. QNX plays the warning through a shared sound driver. A separate guard plays a backup tone if the sound engine stops while a warning is needed. The recording run logged `overruns=0 underruns=0` for each. Check it: [Playback and takeover](tests/target/t9-guest-after.txt). At boot, a script starts the vehicle service, then the guard, then the engine, each only after the one before is ready; a restart on the same disk showed that order with the guard at priority 62 and the engine at 60 ([boot order test](evidence/t12-boot-order.md)).

**Design**. The studio is for the sound engineer who must get a design through a market check. It checks each design against the selected market profile: change the car's speed, see which pitches the warning contains and export the sheet of checked and open rules for that check. The market test passed with 12 captures and 2 studio sheets. Check it: [Market and studio checks](evidence/t6-t7-run.txt)

**Potential Impact**. The people who need this sound most are blind and visually impaired pedestrians. US regulators found hybrid cars of up to 4,536 kg 1.18 times as likely as combustion engine cars to hit a pedestrian. If hybrid and electric cars reach four percent of US registrations in model year 2020, they expect 2,464 injuries to pedestrians and cyclists over the life of that fleet because the cars cannot be heard. Their rule, FMVSS 141, asks for sound in reverse, when stopped with the drive on, and moving forward up to 30 km/h. [Source quotes](evidence/problem-size.md)

A warning only helps if it never drops out, so the guard runs at a higher real time priority than the engine and takes over a stopped engine. On QEMU test machines with both processors loaded, the guard at its real time priority filled the gap within 10.67 ms in 998 and 1,000 of 1,000 stops over two runs; the same guard at normal priority did so in only 611 and 617, with silences up to 143.333 ms, which is 99.54 cm at 25 km/h ([priority test](evidence/t11-priority.md)). Result on a QEMU test machine: backup sound within two sound blocks (10.67 ms) in 1000 of 1000 forced engine stops; the longest time from the last engine block to the first backup block, read from the time stamps of the written sound files, was 6.00 ms (log: 6004253 ns). At 25 km/h a car moves 7.4 cm in 10.67 ms, and 4.2 cm in 6.00 ms. The guard also follows the market profile in use: at 25 km/h it stays quiet under the UN profile and plays a backup tone under the US profile. Check it: [Takeover test](evidence/t5-quiet.txt) · [Distance worked out](evidence/problem-size.md) · [Profile switch test](tests/target/t10-guest-pass.txt)

**Innovation & AI Creativity**. Describe a sound in words to get a draft. The same checks apply to drafts and hand edited designs. A rejected draft leaves the current design in place. A guest test accepted a draft and logged `blocks=375` while the model kept running. Check it: [Draft and refusal check](tests/target/t8-host-after.txt) and [guest run](evidence/4-H2.md). In the fixed test of 50 requests, 45 drafts passed the checker, 2 of them after one retry that sent the refusal reason back to the model. All 5 unsafe requests were refused, and no refusal changed the active design. The draft settings matched the word cues in 18 of 25 scored requests; measured from the sound itself, 10 of 25 matched. [Test results](evidence/t8-pass-rate.md)

## In short

A quiet electric car must make a warning sound at low speed so people nearby can hear it. Quiet Car Voice turns vehicle speed and gear into a warning that changes as the car moves. The market profiles apply checked rules from [UN R138, 01 series](profiles/un_r138_01.profile) and [US FMVSS 141](profiles/us_fmvss_141.profile).

## Try it

Install the build kit and guest image, then set `QVM_IMG` as described in [Build and run](BUILD.md). From the project folder, build the entry and run the first check from the full test suite.

```bash
source ~/qnx800/qnxsdp-env.sh
bash scripts/build.sh
bash tests/target/s0.sh qcv-first-check
```

Look for `S0 PASS`. The check starts and stops its own guest, writes the sound to a file and checks that the guard received every block notice.

To see it running, one command builds the entry, boots a guest with the sound device, starts the vehicle signals, guard, engine and studio, and prints the studio address. Press Ctrl+C to stop it.

```bash
bash scripts/demo.sh
```

A saved run shows the studio page answering and the four services and the sound service running on the guest: [demo run](evidence/demo-run.txt).

To run the full suite, use `bash scripts/gate.sh`. It starts its own guests. The last full run from a fresh boot on QEMU test machines passed all 12 rows, with no other project's guests running: [full test run](evidence/gate-b6dc279.md). Its T8 row checks a model draft, then records a 2 second warning under model load on a QEMU test machine and counts runs of fully silent samples in that digital recording: 0 runs over the 512 frame limit ([gap limit](evidence/t8-audible.md)), the longest 180 frames ([T8 row output](evidence/gate-b6dc279/T8.txt)). The 30 minute version runs on its own (see Limits). An earlier full run passed all 11 rows of that time while 8 to 13 guests ran on the PC; its T8 was a short load check of late blocks, pulse count and file size, with no recording check: [earlier run](evidence/gate-8674dfe.md). The designer test needs a model file and the sound test needs the shared sound driver; [Build and run](BUILD.md) says where each comes from.

## Check it

- [T9 sound recording checks](tests/target/t9-guest-after.txt) measured the engine pitches through the shared driver and found the backup tone on both channels after the engine stopped.
- [T10 profile checks](tests/target/t10-guest-pass.txt) show the guard following the profile in use after a market change in the studio.
- [T5 takeover check](evidence/t5-quiet.txt) logged `completed=1000` forced engine stops with 1 guest running, none over the limit.
- [Designer checks](tests/target/t8-host-after.txt) show an accepted draft rendered and the active design preserved on refusal.

## Limits

Testing used QEMU guests with signal replay. No car or physical speaker was tested. Digital captures do not measure the sound level around a car. Some market rules still need source checks. No legal certification is claimed.

Inside the QEMU emulator on a shared desktop PC, the engine's block timing follows the load of the host PC, so the engine's own target of 0 late blocks in 1,000,000 is left for real hardware. Meanwhile the guard plays a backup tone if the engine's block pulses stop for two blocks (10.67 ms); it does not cover a single late block. [Emulator timing notes](evidence/4-M.md) In a 30 minute run under model load on QEMU test machines, with 0 to 3 guests on the PC, the engine logged all 337,500 blocks as sent, and a check of the 30 minute digital recording found 0 silent runs longer than the test limit of 512 frames (10.7 ms). That check counts runs of fully silent samples in the recording; it does not trace each block through playback or measure what a person hears. The engine's sound output ran empty 28,124 times in that run (an underrun: no sound was queued when the device needed the next block). Each time the engine restarted the output at once, and the longest silent run in the recording was 5.6 ms. The guard stepped in 5 times, for longer stalls; it does not cover underruns. An earlier 30 minute run, with an older recorder and 6 to 13 guests, had 2 silent runs over the limit in its digital recording, of 58.563 ms and 22.625 ms. [30 minute check](evidence/t8-audible.md)

[Design](docs/DESIGN-FILE.md) · [Build](BUILD.md) · [Licence](LICENSE)
