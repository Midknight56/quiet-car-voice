# Build and run

| Item | Value |
| --- | --- |
| QNX version | QNX Software Development Platform 8.0 (free QNX Everywhere licence) |
| Target | QEMU, x86_64, the QNX 8.0 quick start image 0.5.0, stock QEMU 8.2.2 on Ubuntu 24.04 |
| Toolchain | qcc (`ntox86_64`), from the SDP |
| Host | Ubuntu 24.04 with QEMU 8.2 or later. Tested: QEMU 8.2.2 (Ubuntu package 1:8.2.2+ds-0ubuntu1.18) on Ubuntu 24.04.5 LTS under WSL2 |

## Guest setup

The sound tests and the demo need the QEMU virtio sound device, which QEMU added in version 8.2
([QEMU 8.2 release](https://www.qemu.org/2023/12/20/qemu-8-2-0/)). Ubuntu 24.04 ships QEMU 8.2. Ubuntu 22.04 ships an older
QEMU, so use 24.04 or install QEMU 8.2 or later yourself.

Install these with your package manager:

- Guests: `qemu-system-x86 qemu-utils sshpass`
- Build and fetch: `build-essential curl unzip python3 python3-pil`
- Host audio tools for the sound tests: `pulseaudio-utils` (it gives `pactl` and `parec`). T8 records the guest's sound
  through a private sound server; `tools/local-sound-server.sh` downloads that server's packages into `build/` the
  first time, so it needs `apt-get` but no system sound service.
Export `QVM_IMG` with the path to the QNX 8.0 quick start image output folder.
This folder holds `ifs.bin` and `disk-qemu`.

## Model and sound driver

[Qwen2.5 0.5B Instruct model](https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF/blob/6dd44a1/qwen2.5-0.5b-instruct-q4_k_m.gguf)

T8 and the gate fetch the model by themselves the first time, with `bash scripts/fetch-model.sh`. It saves the
pinned file in `build/model/` and checks its size and SHA256. You can also run it yourself first. If the download
fails, T8 stops at once with one line that says what to do.
Set `QCV_MODEL` to the full path of a model file to use it instead.

For sound, the tests use the Virtio Sound Driver from https://github.com/Midknight56/qnx-virtio-snd at the pinned
commit a42d7f7 (`a42d7f78a230a43fbe0ce6e9efcf587e7c9cf096`). Deploy fetches and builds it the first time into
`build/sound/build` with `bash scripts/fetch-sound-driver.sh`, which checks the commit. You can also run it yourself
first, after `source ~/qnx800/qnxsdp-env.sh`. To use another driver build, run
`export QCV_SOUND_DIR=/path/to/sound/build`. That folder, or the `conf` folder next to it, must contain
`io_snd_virtio.conf`; `sndrv-ctrl-virtio_snd.so` and `vsnd-info` go in the same folder or its `x86_64` subfolder.

## Browser

The studio test (T7) uses a pinned headless browser. T7 fetches it the first time with
`bash scripts/fetch-browser.sh`, which checks its size and SHA256. Set `T7_BROWSER` to use another browser binary.
T7 needs 8 GiB of free memory.

## First run, from a fresh setup

Run each step from the repo folder. Each one ends with the line shown, so you know it worked.

1. Install SDP 8.0 and the quick start image for QEMU with the QNX Software Center, and the packages above.
2. `export QVM_IMG=$HOME/qsti/qemu/output` (the quick start image's output folder, which holds `ifs.bin` and
   `disk-qemu`; change the path if you saved the image somewhere else)
3. `source ~/qnx800/qnxsdp-env.sh`
4. `./scripts/build.sh` ends with `aarch64le built avas-engine avas-guard avas-vehicle avas-meter avas-studio`.
5. `bash tests/target/s0.sh` boots its own fresh guest, deploys the services and ends with `S0 PASS`.
6. `bash scripts/demo.sh` boots a guest with the vehicle signals, guard, engine and studio, and prints
   `Studio: http://127.0.0.1:<port>`. Open that address in a browser. Press Ctrl+C to stop. After the stop, the sound the guest played
   is saved as the WAV file `~/qvm/quiet-car-voice-demo/out.wav`. From Windows with WSL2, open
   `\\wsl.localhost\Ubuntu-24.04\home\<your user>\qvm\quiet-car-voice-demo\out.wav`. The next demo run
   replaces it. A saved run is in
   [demo run](evidence/demo-run.txt).
7. Change the sound while the demo runs. In the studio page, set **Gear** to Drive and **Speed** to 5 km/h. The
   **Pitch** reading shows 440 Hz for the default Soft glass design. Pick **Preset: City hum**. The page checks it
   and shows `Design saved for the engine`. In a second terminal, from the repo folder, apply it with the restart
   helper:
   `bash tools/qvm sudo quiet-car-voice-demo sh /tmp/qcv/run/run-guest.sh restart-engine`
   The **Pitch** reading changes to 330 Hz. Press Ctrl+C in the demo terminal: `out.wav` holds the 440 Hz tone and
   then the 330 Hz tone. A saved run of steps 1 to 7 from a clean copy is in [first run](evidence/first-run.md).
8. `./scripts/gate.sh` runs the full suite. It boots and stops its own guests, so no guest needs to be running first.
   It ends with `Red: 0 of 12.`

## Boot the guest by hand (optional)

`./scripts/run-qemu.sh <path to the quick start image's output folder>` boots one guest in the foreground with this
entry's devices, for looking around by hand. The steps above do not need it; stop it before running them.
