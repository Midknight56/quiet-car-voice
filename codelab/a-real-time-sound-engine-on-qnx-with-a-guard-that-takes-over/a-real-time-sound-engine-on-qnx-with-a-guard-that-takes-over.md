summary: Build Quiet Car Voice and check its backup sound from a file.
id: a-real-time-sound-engine-on-qnx-with-a-guard-that-takes-over
categories: qnx, automotive, audio
tags: intermediate, real-time, audio, safety
status: Published
published: 2026-12-02
authors: Adrian Ferguson

# A real time sound engine on QNX with a guard that takes over

## Build the programs

Duration: 04:00

Start in a fresh clone of Quiet Car Voice. Run all the blocks in the same shell on the host. Set up the QNX kit, the stock QNX 8.0 quick start image, and the host tools from [Build and run](../../BUILD.md). Follow its [model and sound driver setup](../../BUILD.md#model-and-sound-driver). The sound driver comes from https://github.com/Midknight56/qnx-virtio-snd at commit a42d7f7; the fetch script below clones and builds it.

```bash
set -euo pipefail
source ~/qnx800/qnxsdp-env.sh
bash scripts/build.sh
bash scripts/fetch-model.sh
bash scripts/fetch-sound-driver.sh

lab=codelab/a-real-time-sound-engine-on-qnx-with-a-guard-that-takes-over
mkdir -p build/codelab
qcc -Vgcc_ntox86_64 -Wall -Wextra -Werror "$lab/stop-engine.c" -o build/codelab/stop-engine
```

```text
x86_64 built avas-engine avas-guard avas-vehicle avas-meter avas-studio
aarch64le built avas-engine avas-guard avas-vehicle avas-meter avas-studio
Model downloaded and verified: build/model/qwen2.5-0.5b-instruct-q4_k_m.gguf
Sound driver ready: build/sound/build (commit a42d7f7)
```

The build makes the engine, guard and meter for the guest. The model fetch checks the model used by the design workflow. The measurements in this lab use a preset design.

## Start the guest, vehicle and guard

Duration: 03:00

Start a fresh guest with [the guest launcher](../../tools/qvm). It writes audio from the sound device to a file and runs without a window. Load the sound driver. For the measurements, the engine and guard each write directly to their own raw sound file.

```bash
guest=${QCV_LAB_GUEST:-qcv-lab-$$}
boot_log=build/codelab/boot.log
until bash tools/qvm up "$guest" --sound -- -no-reboot >"$boot_log" 2>&1; do
    if ! grep -Eq 'limit reached|only .* MB free|lock busy' "$boot_log"; then
        bash tools/qvm down "$guest"
        exit 1
    fi
    sleep 60
done
trap 'bash tools/qvm down "$guest"' EXIT
echo 'Fresh guest ready'
bash scripts/deploy.sh "$guest" --sound
bash tools/qvm put "$guest" "$lab/guest.sh" build/codelab/stop-engine \
    presets/un.design profiles/un_r138_01.profile /tmp/qcv/
bash tools/qvm sudo "$guest" chmod 755 /tmp/qcv/stop-engine
bash tools/qvm sudo "$guest" sh /tmp/qcv/guest.sh start
```

```text
Fresh guest ready
Vehicle signals ready at /dev/vehicle
guard ready
```

The vehicle service gives the engine a place to read speed and gear. Start the guard before the engine so it can receive the first block pulse.

## Capture the engine at two speeds

Duration: 02:00

Run the engine at 5 and 20 km/h. The [guest commands](guest.sh) replay fresh vehicle signals while each file records. The [signal meter](../../tools/avas-meter.md) reads both files. Hz means cycles per second.

```bash
bash tools/qvm sudo "$guest" sh /tmp/qcv/guest.sh pitch
for label in slow fast; do
    bash tools/qvm get "$guest" "/dev/shmem/qcv-lab-$label.pcm" build/codelab/
done
```

```text
Engine capture: 5 km/h, 375 blocks
Engine capture: 20 km/h, 375 blocks
pitch_Hz,439.999978,506.000172
pitch_slope_pct_per_kmh,1.00000297,
```

The meter prints the pitch for each speed, then the change per km/h as a percent of the first pitch. The higher pitch shows that the sound follows speed. The two capture files are in `build/codelab/`.

## Stop the engine and check the backup

Duration: 02:00

Start the engine again at 5 km/h. The [stop helper](stop-engine.c) records the time just before it stops the engine. The guard logs when its first backup block reaches the file. The lab checks that this gap fits within the Quiet Car Voice limit of two audio blocks. It then checks the captured backup for the two tones at 500 and 1000 Hz.

```bash
active_guests() {
    bash tools/qvm list | awk '$2 == "active" { ++count } END { print count + 0 }'
}
before=$(active_guests)
result=0
bash tools/qvm sudo "$guest" sh /tmp/qcv/guest.sh takeover >build/codelab/takeover.txt 2>&1 || result=$?
after=$(active_guests)
awk -v before="$before" -v after="$after" '
    /^Guard backup:/ { printf "[active guests at start=%s end=%s] ", before, after }
    { print }
' build/codelab/takeover.txt
test "$result" -eq 0
bash tools/qvm get "$guest" /dev/shmem/qcv-lab-backup.pcm build/codelab/
```

```text
[active guests at start=9 end=9] Guard backup: disconnect, stop to first backup write=725287 ns, limit=10666666 ns
band_500_Hz_dBFS,-18.0617322
band_1000_Hz_dBFS,-18.062196
```

The guard can start backup when the engine disconnects or misses a pulse. The time here covers the stop request through the first backup file write in this run, on a QEMU test machine on a shared PC (0.73 ms in this run). It is not a hardware timing. The meter reports the level in each of the two tone bands. dBFS measures the level against the largest digital signal.

## Read the priorities and block pulse

Duration: 02:00

```bash
grep -E '^#define AVAS_(ENGINE_PRIORITY|GUARD_PRIORITY|BLOCK_PULSE) ' include/avas_msgs.h
```

```text
#define AVAS_ENGINE_PRIORITY 60
#define AVAS_GUARD_PRIORITY 62
#define AVAS_BLOCK_PULSE 1
```

Priority 62 lets the guard run ahead of the engine at priority 60 when both can run on the same core. The engine sends a block pulse, a short message with code 1, after each successful write. Its value carries a sequence number and three flags. They tell the guard if the input is old, if the block has sound and if sound is required. If sound is required and the pulse is missing or the block is silent, the guard can write the backup sound.

Read the [pulse fields](../../include/avas_msgs.h), the [engine loop](../../src/engine/main.c) and the [guard deadline rule](../../src/guard/watch.h). The three capture files remain on the host.

## Check the service order after a reboot

Duration: 03:00

Install the three services and the [boot script](../../conf/start_avas.sh). Stop the guest and start it again with the same disk. The image runs the script on startup. The script waits for `/dev/vehicle` before starting the guard. It waits for the `avas_guard` name before starting the engine.

```bash
bash scripts/deploy.sh "$guest" --boot
bash tools/qvm sudo "$guest" 'on -d shutdown -q </dev/null >/dev/null 2>&1'
for attempt in {1..15}; do
    state=$(bash tools/qvm list | awk -v guest="$guest" '$1 == guest { print $2 }')
    if [[ $state == inactive ]]; then break; fi
    sleep 1
done
test "$state" = inactive
bash tools/qvm down "$guest"
bash tools/qvm up "$guest" --keep -- -no-reboot >"$boot_log" 2>&1
bash tests/target/t12-boot-order.sh "$guest"
bash tools/qvm down "$guest"
trap - EXIT
```

The check reads the launch log from this boot and checks the three running priorities. The vehicle starts at priority 10 and runs at the engine's priority of 60 while serving its reads. The guard runs at priority 62. The boot session sends sound to files in guest memory. The engine runs one capture session of up to one hour.
