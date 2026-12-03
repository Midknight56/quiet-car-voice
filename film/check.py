"""Check the finished film and read the visible text every two seconds."""

import argparse
import json
import math
import os
from pathlib import Path
import re
import subprocess
import tempfile


BANNED = re.compile(
    r"qemu|pulseaudio|co[d]ex|cl[a]ude|open[a]i|anthr[o]pic|gem[i]ni|chromium|"
    r"ffmpeg|ffprobe|tesseract|asciinema|playwright|llama|qwen|hugging\s*face|"
    r"\b(?:pulse|g[p]t|ai|fake|sandbox|simulated|sshpass|qvm|sudo)\b", re.I
)
DASH = re.compile(r"[^\W\d_]\s*[-\u2010-\u2015\u2212]\s*[^\W\d_]")
TIME_LINE = re.compile(r"(\d\d:\d\d:\d\d,\d{3}) --> (\d\d:\d\d:\d\d,\d{3})")


def media(program, *args):
    return subprocess.run(
        [program, *map(str, args)], check=True, capture_output=True, timeout=180
    )


def read_text(image):
    result = subprocess.run(
        ["tesseract", str(image), "stdout", "-l", "eng", "--psm", "11"],
        check=True, capture_output=True, text=True, timeout=30,
        env={**os.environ, "OMP_THREAD_LIMIT": "1"},
    )
    return " ".join(result.stdout.split())


def check_opening(path):
    regions = (
        ("studio left", "crop=iw/2:ih*2/3:0:0", ("quiet car voice", "drive state")),
        ("studio right", "crop=iw*9/16:ih*2/3:iw*7/16:0", ("spectrum", "design preview")),
        ("lower strip", "crop=iw:ih/4:0:ih*2/3", ("guest terminal", "qnx", "guest sound waveform")),
    )
    errors = []
    with tempfile.TemporaryDirectory(prefix="qcv-opening-") as folder:
        image = Path(folder) / "frame.png"
        for second in (2, 8):
            for name, crop, labels in regions:
                media("ffmpeg", "-v", "error", "-y", "-ss", second, "-i", path,
                      "-vf", crop, "-frames:v", 1, "-threads", 1, image)
                words = read_text(image).lower()
                missing = [label for label in labels if label not in words]
                if missing:
                    errors.append(f"FAIL {second} s {name} is missing {', '.join(missing)}")
    if errors:
        raise ValueError("\n".join(errors))
    print("PASS Studio, terminal strip and waveform labels at 2 s and 8 s.")


def check_words(path, duration, report):
    with tempfile.TemporaryDirectory(prefix="qcv-film-") as work:
        media("ffmpeg", "-v", "error", "-threads", 2, "-i", path,
              "-vf", r"select=isnan(prev_selected_t)+gte(t-prev_selected_t\,2)",
              "-fps_mode", "vfr", "-threads", 1, Path(work) / "%03d.png")
        images = sorted(Path(work).glob("*.png"))
        if len(images) != math.ceil(duration / 2):
            raise ValueError("Unexpected number of sampled frames")
        rows, errors = [], []
        for index, image in enumerate(images):
            words = read_text(image)
            second = index * 2
            rows.append(f"{second:02d} s | {words}")
            if BANNED.search(words):
                errors.append(f"FAIL Blocked word at {second} s")
            elif not words:
                errors.append(f"FAIL Unreadable frame at {second} s")
    status = errors or [f"PASS {len(rows)} frames at 2 s intervals. No blocked words found."]
    if report:
        report.write_text("\n".join([*status, "", *rows]) + "\n", encoding="utf-8")
    if errors:
        raise ValueError("\n".join(errors))
    print(status[0])


def to_seconds(stamp):
    hours, minutes, tail = stamp.split(":")
    seconds, millis = tail.split(",")
    return int(hours) * 3600 + int(minutes) * 60 + int(seconds) + int(millis) / 1000


def check_captions(path, duration):
    duration = round(duration, 3)
    last = 0
    for index, block in enumerate(path.read_text(encoding="utf-8").strip().split("\n\n"), 1):
        number, time_line, words = block.splitlines()
        match = TIME_LINE.fullmatch(time_line)
        if number != str(index) or not match or BANNED.search(words) or DASH.search(words):
            raise ValueError(f"Invalid caption {index}")
        start, end = map(to_seconds, match.groups())
        if not words or not last <= start < end <= duration:
            raise ValueError(f"Invalid interval for caption {index}")
        last = end
    print(f"PASS {index} caption blocks")


def check_audio(path, streams, duration):
    audio = [stream for stream in streams if stream["codec_type"] == "audio"]
    if len(audio) != 1 or audio[0]["channels"] != 2:
        raise ValueError("Expected one stereo audio track")
    if abs(float(audio[0]["duration"]) - duration) > 0.1:
        raise ValueError("Audio and picture lengths differ")
    volume = media("ffmpeg", "-hide_banner", "-i", path, "-vn",
                   "-af", "volumedetect", "-f", "null", "-")
    match = re.search(rb"max_volume: (-?[\d.]+) dB", volume.stderr)
    peak = float(match.group(1)) if match else 0
    if not -35 <= peak <= -3:
        raise ValueError(f"Audio peak {peak:.1f} dBFS is outside the accepted range")
    print(f"PASS stereo audio peak {peak:.1f} dBFS")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("film", type=Path)
    parser.add_argument("--evidence", type=Path)
    parser.add_argument("--words-only", action="store_true")
    args = parser.parse_args()
    try:
        data = json.loads(media("ffprobe", "-v", "error", "-show_streams",
                                "-of", "json", args.film).stdout)
        streams = data["streams"]
        video, = [stream for stream in streams if stream["codec_type"] == "video"]
        duration = float(video["duration"])
        if not 0 < duration < 180:
            raise ValueError("Film must be under three minutes")
        if not args.words_only:
            if args.evidence is None:
                parser.error("Provide the evidence folder for the finished film check")
            check_captions(args.evidence / "captions.srt", duration)
            check_audio(args.film, streams, duration)
            check_opening(args.film)
        report = args.evidence / "word-check.txt" if args.evidence else None
        check_words(args.film, duration, report)
    except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
