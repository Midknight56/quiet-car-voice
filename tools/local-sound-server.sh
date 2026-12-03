#!/bin/bash
# Start a private PulseAudio server for T8's file recording, unpacked into the user's cache (no system install).
# Prints the server address for PULSE_SERVER. Speakers are never used: T8 records a null sink.
set -euo pipefail
root=${QCV_AUDIO_HOME:-$HOME/.cache/qcv-audio}
socket=$root/run/native
if PULSE_SERVER=unix:$socket pactl info >/dev/null 2>&1; then echo "unix:$socket"; exit 0; fi
if [[ ! -x $root/usr/bin/pulseaudio ]]; then
    mkdir -p "$root/debs"
    (cd "$root/debs" && apt-get download pulseaudio libpulsedsp libtdb1 libwebrtc-audio-processing1 libsoxr0 liborc-0.4-0t64 libfftw3-single3 libspeexdsp1 >/dev/null 2>&1 ||
        apt-get download pulseaudio libtdb1 libwebrtc-audio-processing1 libsoxr0 libspeexdsp1 >/dev/null)
    for deb in "$root"/debs/*.deb; do dpkg -x "$deb" "$root"; done
fi
mkdir -p "$root/run"
rm -f "$root/run/pulse/pid"
modules=$(ls -d "$root"/usr/lib/pulse-*/modules | head -1)
export LD_LIBRARY_PATH="$modules:$root/usr/lib/x86_64-linux-gnu:$root/usr/lib/x86_64-linux-gnu/pulseaudio${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
# Same server form as the virtio sound driver's capture test: one config file, no shared memory, no D-Bus
# (a private server must not take the session name org.PulseAudio1 that other tests need).
printf '.fail
load-module module-native-protocol-unix socket=%s auth-anonymous=1 auth-cookie-enabled=0
load-module module-null-sink sink_name=qcv_idle format=s16le rate=48000 channels=2
' "$socket" >"$root/run/input.pa"
DBUS_SESSION_BUS_ADDRESS=unix:path=$root/run/no-bus PULSE_RUNTIME_PATH=$root/run/pulse PULSE_STATE_PATH=$root/run/state     "$root/usr/bin/pulseaudio" --dl-search-path="$modules" -n -F "$root/run/input.pa" --daemonize=no     --use-pid-file=no --exit-idle-time=-1 --disable-shm=yes >"$root/run/server.log" 2>&1 </dev/null &
mkdir -p "$root/run/pulse"
echo $! >"$root/run/pulse/pid"
for _ in $(seq 1 50); do
    if PULSE_SERVER=unix:$socket pactl info >/dev/null 2>&1; then echo "unix:$socket"; exit 0; fi
    sleep 0.1
done
echo 'Local sound server did not start. See '"$root/run/server.log" >&2
exit 1
