import argparse
import sys
import wave


RATE = 48_000
BLOCK_FRAMES = 256
GAP_LIMIT = 2 * BLOCK_FRAMES


def measure(path, seconds):
    # Ignore only the silence before playback starts. Once it starts, test
    # every frame of the expected warning, including silence at the end.
    remaining = seconds * RATE
    started = False
    run = gaps = longest = 0
    with wave.open(path, "rb") as recording:
        if (recording.getframerate(), recording.getnchannels(), recording.getsampwidth()) != (RATE, 2, 2):
            raise ValueError("expected stereo 48 kHz signed 16 bit recording")
        while remaining:
            data = recording.readframes(min(remaining, RATE))
            if not data:
                if not started:
                    raise ValueError("no warning sound in the recording")
                raise ValueError("recording ended before the warning window")
            for frame in memoryview(data).cast("I"):
                if not started:
                    if frame == 0:
                        continue
                    started = True
                remaining -= 1
                if frame == 0:
                    run += 1
                    if run == GAP_LIMIT + 1:
                        gaps += 1
                    longest = max(longest, run)
                else:
                    run = 0
    return gaps, longest


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("recording")
    parser.add_argument("seconds", type=int, choices=range(1, 3601), metavar="SECONDS")
    args = parser.parse_args()
    try:
        gaps, longest = measure(args.recording, args.seconds)
    except (ValueError, OSError, wave.Error, EOFError) as error:
        sys.exit(f"T8 RED: {error}")
    frames = args.seconds * RATE
    blocks = (frames + BLOCK_FRAMES - 1) // BLOCK_FRAMES
    status = "RED" if gaps else "PASS"
    print(f"T8 {status}: seconds={args.seconds} blocks={blocks} gaps={gaps} longest_silent_frames={longest}")
    return int(gaps != 0)


if __name__ == "__main__":
    sys.exit(main())
