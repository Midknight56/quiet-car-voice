#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT=$PWD

mkdir -p build
scratch=$(mktemp -d build/avas-meter-test.XXXXXX)
guest=
machine=${1:-}
cleanup() {
    if [[ -n $guest ]]; then
        bash "$ROOT/tools/qvm" ssh "$machine" "rm -r '$guest'"
    fi
    rm -r -- "$scratch"
}
trap cleanup EXIT
gcc -std=c11 -Wall -Wextra -Werror -O2 -Iinclude -Isrc/dsp \
    tools/avas-meter.c src/dsp/*.c -lm -o "$scratch/avas-meter"
python3 - "$scratch" <<'PY'
import math
from pathlib import Path
import struct
import sys

folder = Path(sys.argv[1])
frames = 24101
for name, hz, peak, sign in (("slow", 400.3, 0.25, 1), ("fast", 460.345, 0.125, -1)):
    with (folder / (name + ".pcm")).open("wb") as file:
        for i in range(frames):
            sample = round(32768 * peak * math.sin(math.tau * hz * i / 48000))
            file.write(struct.pack("<hh", sample, sign * sample))
(folder / "silence.pcm").write_bytes(bytes(frames * 4))
(folder / "partial.pcm").write_bytes(b"\x00" * 5)
(folder / "empty.pcm").write_bytes(b"")
PY

host="$scratch/avas-meter"
"$host" "$scratch/slow.pcm" 5 "$scratch/fast.pcm" 20 > "$scratch/host-tones.csv"
"$host" "$scratch/silence.pcm" > "$scratch/host-silence.csv"
refuses() {
    if "$host" "$@" > "$scratch/refused.csv" 2> "$scratch/refused.log"; then
        echo "Accepted invalid meter input: $*" >&2
        exit 1
    fi
    test ! -s "$scratch/refused.csv"
    test -s "$scratch/refused.log"
}
refuses
refuses "$scratch/partial.pcm"
refuses "$scratch/empty.pcm"
refuses "$scratch/missing.pcm"
refuses "$scratch/slow.pcm" NaN "$scratch/fast.pcm" 20
refuses "$scratch/slow.pcm" 5 "$scratch/fast.pcm" 5
refuses "$scratch/slow.pcm" 5 "$scratch/partial.pcm" 20

if [[ -n $machine ]]; then
    guest_path="/tmp/$(basename "$scratch")"
    bash "$ROOT/tools/qvm" ssh "$machine" "mkdir '$guest_path'"
    guest=$guest_path
    bash "$ROOT/tools/qvm" put "$machine" build/x86_64/avas-meter "$scratch"/{slow,fast,silence}.pcm "$guest"
    bash "$ROOT/tools/qvm" ssh "$machine" "chmod +x '$guest/avas-meter' && '$guest/avas-meter' '$guest/slow.pcm' 5 '$guest/fast.pcm' 20" |
        tr -d '\r' > "$scratch/guest-tones.csv"
    bash "$ROOT/tools/qvm" ssh "$machine" "'$guest/avas-meter' '$guest/silence.pcm'" |
        tr -d '\r' > "$scratch/guest-silence.csv"
fi

python3 - "$scratch" <<'PY'
import csv
import math
from pathlib import Path
import sys

folder = Path(sys.argv[1])

def read(name, header):
    with (folder / name).open() as file:
        rows = list(csv.reader(file))
    assert rows[0] == header, rows[0]
    assert len({row[0] for row in rows}) == len(rows)
    assert all(len(row) == len(header) for row in rows)
    return {row[0]: tuple(float(value) if value else math.nan for value in row[1:])
            for row in rows[1:]}

tone_header = ["metric", "first", "last"]
silence_header = ["metric", "first"]
host_tones = read("host-tones.csv", tone_header)
host_silence = read("host-silence.csv", silence_header)
bands = {key for key in host_tones if key.startswith("band_") and key.endswith("_dBFS")}
assert len(bands) == 31
assert host_tones["speed_kmh"] == (5, 20)
for index, (hz, peak, band) in enumerate(((400.3, 0.25, "400"), (460.345, 0.125, "500"))):
    dbfs = 20 * math.log10(peak)
    key = f"band_{band}_Hz_dBFS"
    assert abs(host_tones["pitch_Hz"][index] - hz) < 0.15
    assert abs(host_tones["rms_dBFS"][index] - dbfs) < 0.05
    assert abs(host_tones[key][index] - dbfs) < 0.05
    assert all(host_tones[other][index] < dbfs - 30 for other in bands - {key})
assert abs(host_tones["pitch_slope_pct_per_kmh"][0] - 1) < 0.005
assert math.isnan(host_silence["pitch_Hz"][0])
assert all(host_silence[key] == (-math.inf,) for key in bands | {"rms_dBFS"})
print("PASS host meter sheets and invalid capture checks")

if (folder / "guest-tones.csv").exists():
    for name, header, host in (("tones", tone_header, host_tones),
                               ("silence", silence_header, host_silence)):
        guest = read(f"guest-{name}.csv", header)
        assert guest.keys() == host.keys()
        for key, values in host.items():
            tolerance = {"pitch_Hz": 0.15, "pitch_slope_pct_per_kmh": 0.005,
                         "speed_kmh": 0}.get(key, 0.05)
            assert len(values) == len(guest[key])
            for first, second in zip(values, guest[key]):
                assert (first == second or (math.isnan(first) and math.isnan(second))
                        or abs(first - second) <= tolerance), (key, first, second)
    print("PASS host and guest meter sheets within the stated tolerances")
PY
