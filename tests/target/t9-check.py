#!/usr/bin/env python3
import math
import sys
import wave
from array import array
from itertools import groupby


RATE = 48_000
WINDOW = RATE // 4
PITCHES = (240, 252, 264, 276)
FREQUENCIES = (*PITCHES, 500, 1000)
HANN = [0.5 - 0.5 * math.cos(2 * math.pi * i / WINDOW) for i in range(WINDOW)]


def peak(window, frequency):
    factor = 2 * math.cos(2 * math.pi * frequency / RATE)
    last = previous = 0.0
    for sample in window:
        last, previous = sample + factor * last - previous, last
    power = last * last + previous * previous - factor * last * previous
    return 4 * math.sqrt(max(0.0, power)) / (WINDOW * 32768)


def label(left, right):
    levels = [min(peak(left, hz), peak(right, hz)) for hz in FREQUENCIES]
    pitches, backup = levels[:4], levels[4:]
    if min(backup) >= 0.06 and max(pitches) < 0.02:
        return "backup"
    best = max(range(4), key=pitches.__getitem__)
    if pitches[best] >= 0.06 and max(pitches[:best] + pitches[best + 1:]) < pitches[best] / 3:
        return PITCHES[best]
    return None


def check(path):
    with wave.open(path, "rb") as wav:
        if (wav.getframerate(), wav.getnchannels(), wav.getsampwidth()) != (RATE, 2, 2):
            raise ValueError("expected stereo 48 kHz signed 16 bit recording")
        audio = array("h", wav.readframes(wav.getnframes()))
    if sys.byteorder != "little":
        audio.byteswap()
    left, right = audio[::2], audio[1::2]
    if not left:
        raise ValueError("empty recording")
    last = next((i + 1 for i in range(len(left) - 1, -1, -1) if left[i] or right[i]), 0)
    left, right = left[:last], right[:last]
    windows = []
    labels = []
    for start in range(0, last - WINDOW + 1, WINDOW):
        pair = tuple([sample * weight for sample, weight in zip(channel[start:start + WINDOW], HANN)]
                     for channel in (left, right))
        windows.append(pair)
        labels.append(label(*pair))

    runs = [(name, len(list(indices))) for name, indices in groupby(labels)]
    cursor = 0
    for speed, expected in zip((5, 10, 15, 20), PITCHES):
        start = next((i for i in range(cursor, len(labels) - 1)
                      if labels[i:i + 2] == [expected, expected]), None)
        if start is None:
            raise ValueError(f"no sustained {expected} Hz for {speed} km/h. Windows: {runs}")
        measured = [max(range(expected - 5, expected + 6), key=lambda hz: peak(window, hz))
                    for window in windows[start + 1]]
        if any(abs(hz - expected) > 2 for hz in measured):
            raise ValueError(f"{speed} km/h pitch {measured} Hz is outside the T4 range")
        print(f"T9 {speed} km/h pitch: {measured[0]} and {measured[1]} Hz")
        cursor = start + 2

    last_engine = max(i for i in range(cursor - 1, len(labels)) if labels[i] == PITCHES[-1])
    backup = next((i for i in range(last_engine + 1, len(labels) - 1)
                   if labels[i:i + 2] == ["backup", "backup"]), None)
    if backup is None:
        raise ValueError(f"no sustained 500 and 1000 Hz backup after the engine. Windows: {runs}")
    gap = max((sum(1 for _ in frames) for silent, frames in groupby(
        a == b == 0 for a, b in zip(left[last_engine * WINDOW:(backup + 2) * WINDOW],
                                   right[last_engine * WINDOW:(backup + 2) * WINDOW])) if silent), default=0)
    print(f"T9 backup: 500 and 1000 Hz on both channels. Longest handover silence: {gap} frames")
    print("T9 PASS")


if __name__ == "__main__":
    try:
        check(sys.argv[1])
    except (ValueError, OSError, wave.Error, EOFError) as error:
        sys.exit(f"T9 RED: {error}")
