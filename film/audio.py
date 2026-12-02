"""Find the real tones and map their recording to the picture clock."""

from array import array
import math
from statistics import median
import sys
import wave

from check import media


RATE = 48000
STEP = 0.125
WINDOW = int(RATE * STEP)
# The engine applies each design's slope from its 5 km/h base pitch.
TONES = {"glass_5": 440, "city_5": 330, "city_10": 350, "city_15": 370, "city_20": 389}
FREQUENCIES = (*TONES.values(), 500, 1000)
HANN = [0.5 - 0.5 * math.cos(2 * math.pi * i / WINDOW) for i in range(WINDOW)]
COEFFICIENTS = [2 * math.cos(2 * math.pi * hz / RATE) for hz in FREQUENCIES]


def read_wave(path):
    with wave.open(str(path), "rb") as file:
        if (file.getframerate(), file.getnchannels(), file.getsampwidth()) != (RATE, 2, 2):
            raise ValueError("Expected a stereo sound device recording at 48 kHz")
        raw = file.readframes(file.getnframes())
    return decode(raw)


def decode(raw):
    samples = array("h", raw)
    if sys.byteorder != "little":
        samples.byteswap()
    if not samples:
        raise ValueError("The audio recording is empty")
    return samples


def amplitude(window, coefficient):
    current = previous = 0.0
    for sample in window:
        current, previous = sample + coefficient * current - previous, current
    power = current * current + previous * previous - coefficient * current * previous
    return 4 * math.sqrt(max(0.0, power)) / (WINDOW * 32768)


def classify(samples):
    labels = []
    for start in range(0, len(samples) - 2 * WINDOW + 1, 2 * WINDOW):
        left = [weight * sample for weight, sample in zip(HANN, samples[start:start + 2 * WINDOW:2])]
        right = [weight * sample for weight, sample in zip(HANN, samples[start + 1:start + 2 * WINDOW:2])]
        levels = [min(amplitude(left, c), amplitude(right, c)) for c in COEFFICIENTS]
        i = max(range(len(levels) - 2), key=levels.__getitem__)
        if min(levels[-2:]) > 0.04 and levels[i] < 0.04:
            labels.append("stop")
        elif levels[i] > 0.05 and levels[i] > 1.5 * max(levels[:i] + levels[i + 1:]):
            labels.append(tuple(TONES)[i])
        else:
            labels.append(None)
    return labels


def locate(samples):
    labels = classify(samples)
    onsets = {}
    cursor = 0
    for name in (*TONES, "stop"):
        onset = next((i for i in range(cursor, len(labels) - 4)
                      if labels[i:i + 5] == [name] * 5), None)
        if onset is None:
            raise ValueError(f"No sustained stereo tone for {name}")
        onsets[name] = onset * STEP
        cursor = onset + 5
    return onsets


def align(path, events):
    samples = read_wave(path)
    onsets = locate(samples)
    offsets = [onsets[name] - events[name] for name in onsets]
    offset = median(offsets)
    if max(abs(value - offset) for value in offsets) > 0.55:
        raise ValueError(f"Sound and picture transitions disagree: {offsets}")
    return offset, onsets, level(samples)


def level(samples):
    peak = max(map(abs, samples))
    return 20 * math.log10(peak / 32768) if peak else -math.inf


def measure_tones(path, onsets):
    samples = read_wave(path)
    expected = {name: (hz,) for name, hz in TONES.items()}
    expected["stop"] = (500, 1000)
    result = {}
    for name, frequencies in expected.items():
        start = int((onsets[name] + 2 * STEP) * RATE) * 2
        channels = [samples[start + i:start + 2 * WINDOW:2] for i in range(2)]
        windows = [[weight * sample for weight, sample in zip(HANN, channel)] for channel in channels]
        measured = []
        for hz in frequencies:
            candidates = range(hz - 3, hz + 4)
            coefficients = {f: 2 * math.cos(2 * math.pi * f / RATE) for f in candidates}
            left, right = (max(candidates, key=lambda f: amplitude(window, coefficients[f]))
                           for window in windows)
            if max(abs(left - hz), abs(right - hz)) > 2:
                raise ValueError(f"Unexpected pitch for {name}: {left} and {right} Hz")
            measured.append((left, right))
        result[name] = measured
    return result


def check_mix(path, events, origin):
    samples = decode(media("ffmpeg", "-v", "error", "-i", path, "-map", "0:a:0",
                           "-ar", RATE, "-ac", 2, "-f", "s16le", "-").stdout)
    onsets = locate(samples)
    errors = {name: round(onset + origin - events[name], 3) for name, onset in onsets.items()}
    if max(map(abs, errors.values())) > 0.55:
        raise ValueError(f"Published audio does not match the actions: {errors}")
    peak = level(samples)
    if not -35 <= peak <= -3:
        raise ValueError(f"Published audio peak is {peak:.2f} dBFS")
    return onsets, errors, peak
