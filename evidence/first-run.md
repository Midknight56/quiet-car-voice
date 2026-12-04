# First run from a clean setup, with a preset change, 4 Dec 2026

One saved run of the [first run steps](../BUILD.md#first-run-from-a-fresh-setup) on QEMU test machines, from a clean
copy of main commit 2759566 (no build folder, no cached driver, no sibling driver repo). Full output:
[log](first-run/log.txt). The saved sound: [out.wav](first-run/out.wav) (17.9 seconds, 44100 Hz stereo, SHA256
`5969c90a3bcdf0f2562f47dd3d40bd9b0e24ef930e2a168cc550ee4201155b7f`).

| Step | Result |
| --- | --- |
| Tools | QEMU 8.2.2 on Ubuntu 24.04.5 LTS; `pactl` and `parec` present |
| `export QVM_IMG=$HOME/qsti/qemu/output` | folder holds `ifs.bin` and `disk-qemu` |
| `./scripts/build.sh` | `aarch64le built avas-engine avas-guard avas-vehicle avas-meter avas-studio` |
| Pinned driver fetch | `Sound driver ready: build/sound/build (commit a42d7f7)` |
| `bash tests/target/s0.sh` | `S0 PASS` |
| Demo guest with sound | `Studio: http://127.0.0.1:22212` |
| Saved design, Drive at 5 km/h | studio reads Soft glass, 5 km/h, pitch 440.00889 Hz |
| Preset City hum, Check and save | `Design saved for the engine` |
| Restart helper | engine restarted with the saved design |
| Drive at 5 km/h | studio reads City hum, 5 km/h, pitch 330.01804 Hz |
| Saved sound, by second | seconds 0 to 8 at 440 Hz, seconds 9 to 16 at 330 Hz |

The pitch per second compares the signal power at 330 Hz and 440 Hz in each one second block of `out.wav`; the
script is in the log.

How this run differs from a reader's first run:

- The driver repo is private for now, so the fetch used `QCV_SOUND_REPO` set to a local copy of the same repo. The
  fetch script's own clone, pinned commit check and build ran unchanged.
- The run drove the studio the way the page does, from the shell: it loaded the preset and sent it to Check and save
  (`/preset/city`, then `/design`), and it set Drive at 5 km/h with the vehicle replay tool. In the page, these are
  the Preset menu, and the Gear and Speed controls.
- The first attempt at 2:46 AM did not set the speed: the replay command lost its quoting inside the guest, so the
  sound file held 1.1 seconds. That attempt stays in the log. The run at 2:48 AM put the command in a small script.
