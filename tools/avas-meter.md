# Signal meter

Run the command on a closed capture file. It reads signed 16 bit little endian samples at 48000 frames per second. Each frame is left then right. The file has no header.

```bash
avas-meter capture.pcm
avas-meter slow.pcm 5 fast.pcm 20
```

The command writes CSV to standard output. The first column names the measure. The next column holds the first capture. A speed pair adds the last capture and one slope value. Slope is the percent of the first pitch gained per km/h. It is negative if pitch falls as speed rises.

Pitch is in Hz. Level is in dBFS, decibels relative to a full scale sine. RMS is the square root of the mean square over both channels, including any constant offset, shown in dBFS. Band power and pitch use both channels after removing each channel's mean and applying a Hann window. A Hann window tapers the samples at the edges of the capture.

The 31 bands run from 20 Hz through 20 kHz in nominal third octave order. The command sums the power of the frequency bins within each band. Short captures have wider bins. Use longer captures for low tones or tones close to band edges. Pitch reports the strongest narrow peak when it stands above the nearby spectrum. A missing pitch or slope appears as `nan`, and zero power appears as `-inf`. These are digital readings. Acoustic levels require a calibrated measurement.

## Check

Run the host cases and the command check from the worktree root.

```bash
make -C tests/host test CASE=4-C
bash tools/avas-meter-test.sh
```

For guest parity, source the QNX kit, run `bash scripts/build.sh`, then pass the name of an already running guest to `bash tools/avas-meter-test.sh`. The check uses the same files on the host and guest. Take down the guest when finished.

The T2 checks allow 0.15 Hz for pitch, 0.05 dBFS for tone level and 0.005 percentage points per km/h for slope. They check that each reference tone lands in its named band and that the other bands are at least 30 dB lower.
