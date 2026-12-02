"""Check the two tone stage and report silence in its recording."""

import array
import runpy
import sys
import wave


def check(validator, recording):
    tone_level = runpy.run_path(validator)["tone_level"]
    with wave.open(recording, "rb") as wav:
        rate, channels, width = wav.getframerate(), wav.getnchannels(), wav.getsampwidth()
        if (rate, channels, width) != (48000, 2, 2):
            raise ValueError("expected 48000 Hz stereo S16")
        frames = wav.getnframes()
        samples = array.array("h", wav.readframes(frames))
    if sys.byteorder != "little":
        samples.byteswap()
    if len(samples) != frames * channels:
        raise ValueError("WAV payload is shorter than its header")

    window = rate // 4
    consecutive = longest = 0
    strongest = None
    for start in range(0, frames - window + 1, window):
        levels = [
            tone_level(samples[2 * start + channel:2 * (start + window):2], hz, rate)
            for channel in range(channels) for hz in (440, 660)
        ]
        if all(0.27 < level < 0.45 for level in levels):
            consecutive += 1
            if consecutive > longest:
                longest, strongest = consecutive, levels
        else:
            consecutive = 0

    leading = gap = longest_gap = 0
    heard = False
    for left, right in zip(samples[0::2], samples[1::2]):
        if left or right:
            if heard:
                longest_gap = max(longest_gap, gap)
            else:
                leading = gap
            heard, gap = True, 0
        else:
            gap += 1
    trailing = gap
    print(f"Recording: {frames} frames")
    print(f"Longest zero run in both channels: {longest_gap * 1000 / rate:.3f} ms inside,"
          f" {leading * 1000 / rate:.3f} ms leading, {trailing * 1000 / rate:.3f} ms trailing")
    if longest < 4:
        raise ValueError("no sustained both tones segment")
    levels = ", ".join(f"{level:.3f}" for level in strongest)
    print(f"PASS both tones: {longest} consecutive quarter second windows."
          f" 440 and 660 Hz peak levels per channel: {levels}")


if __name__ == "__main__":
    try:
        check(*sys.argv[1:])
    except (OSError, EOFError, ValueError, wave.Error) as error:
        sys.exit(f"FAIL {error}")
