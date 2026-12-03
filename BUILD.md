# Build and run

| Item | Value |
| --- | --- |
| QNX version | QNX Software Development Platform 8.0 (free QNX Everywhere licence) |
| Target | QEMU, x86_64, the QNX 8.0 quick start image 0.5.0, stock QEMU 8.2.2 on Ubuntu 24.04 |
| Toolchain | qcc (`ntox86_64`), from the SDP |
| Host | Ubuntu 22.04 or 24.04 (WSL2 works) |

## Guest setup

Install `qemu-system-x86 qemu-utils sshpass python3-pil build-essential curl unzip` with your package manager.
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

## Steps

1. Install SDP 8.0 and the quick start image for QEMU with the QNX Software Center.
2. `source ~/qnx800/qnxsdp-env.sh`
3. `./scripts/build.sh`
4. `./scripts/run-qemu.sh <path to the quick start image's output folder>`
5. `./scripts/gate.sh`
