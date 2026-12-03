import argparse
import re
from pathlib import Path


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("t8_log", type=Path)
    parser.add_argument("engine_log", type=Path)
    args = parser.parse_args()
    run = args.t8_log.read_text()
    engine = args.engine_log.read_text()
    errors = []

    counts = re.findall(r"^T8 engine sound sink overruns=(\d+) underruns=(\d+)$", run, re.M)
    if counts != [("0", "0")]:
        errors.append(f"expected zero engine overruns and underruns, got {counts}")
    recordings = re.findall(
        r"^T8 PASS: seconds=2 blocks=375 gaps=0 longest_silent_frames=(\d+)$",
        run, re.M,
    )
    if len(recordings) != 1 or int(recordings[0]) > 512:
        errors.append("missing a passing two second recording check")

    config = re.findall(
        r"^sound pcm start_threshold=(\d+) avail_min=(\d+) period=(\d+) buffer=(\d+)$",
        engine, re.M,
    )
    if len(config) != 1 or not all(int(value) > 0 for value in config[0]):
        errors.append("missing engine playback settings")
    if re.search(r"^sound pcm underrun\b", engine, re.M):
        errors.append("engine logged a playback underrun")

    for error in errors:
        print(f"T8 PCM RED: {error}")
    if not errors:
        print("T8 PCM PASS: playback settings recorded, no engine underruns, recording passed")
    return int(bool(errors))


if __name__ == "__main__":
    raise SystemExit(main())
