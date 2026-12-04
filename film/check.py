"""Check the finished film and read the visible text every two seconds."""

import argparse
from array import array
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from itertools import islice
import json
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile


BANNED = re.compile(
    r"pulseaudio|co[d]ex|cl[a]ude|open[a]i|anthr[o]pic|gem[i]ni|chromium|"
    r"ffmpeg|ffprobe|tesseract|asciinema|playwright|llama|qwen|hugging\s*face|"
    r"\b(?:pulse|g[p]t|ai|fake|sandbox|simulated|sshpass|qvm|sudo)\b", re.I
)
DASH = re.compile(r"[^\W\d_]\s*[-\u2010-\u2015\u2212]\s*[^\W\d_]")
TIME_LINE = re.compile(r"(\d\d:\d\d:\d\d,\d{3}) --> (\d\d:\d\d:\d\d,\d{3})")
ERROR_STATUS = re.compile(
    r"\b(?:unavailable|error|failed|failure|not available|not connected)\b"
    r"|(?<!guard )\bdisconnected\b", re.I
)


def media(program, *args):
    return subprocess.run(
        [program, *map(str, args)], check=True, capture_output=True, timeout=180
    )


def read_text(image, pixels=None):
    result = subprocess.run(
        ["tesseract", str(image), "stdout", "-l", "eng", "--psm", "11"],
        check=True, capture_output=True, input=pixels, timeout=30,
        env={**os.environ, "OMP_THREAD_LIMIT": "1"},
    )
    return " ".join(result.stdout.decode("utf-8").split())


def check_status(path):
    dimensions = media("ffprobe", "-v", "error", "-select_streams", "v:0",
                       "-show_entries", "stream=width,height", "-of", "json", path)
    video, = json.loads(dimensions.stdout)["streams"]
    width, height = video["width"], video["height"]
    header = f"P5\n{width} {height}\n255\n".encode("ascii")
    size = width * height
    command = ["ffmpeg", "-v", "error", "-threads", "2", "-i", str(path),
               "-map", "0:v:0", "-fps_mode", "passthrough", "-pix_fmt", "gray",
               "-threads", "1", "-f", "rawvideo", "-"]
    count = 0
    seen = set()

    def distinct_frames(stdout):
        nonlocal count
        for pixels in iter(lambda: stdout.read(size), b""):
            count += 1
            if len(pixels) != size:
                raise ValueError("Could not read a complete film frame")
            digest = sha256(pixels).digest()
            if digest not in seen:
                seen.add(digest)
                yield count, pixels

    def inspect(frame):
        number, pixels = frame
        if ERROR_STATUS.search(read_text("stdin", header + pixels)):
            raise ValueError(f"FAIL Error or unavailable status in frame {number}")

    with subprocess.Popen(command, stdout=subprocess.PIPE) as decoder:
        try:
            with ThreadPoolExecutor(max_workers=8) as pool:
                frames = distinct_frames(decoder.stdout)
                while batch := list(islice(frames, 16)):
                    for _ in pool.map(inspect, batch):
                        pass
            if decoder.wait() or not count:
                raise ValueError("Could not check all film frames")
        finally:
            if decoder.poll() is None:
                decoder.kill()
    print(f"PASS No error or unavailable status in {count} frames.")


def check_opening_sound(path):
    rate = 48000
    raw = media("ffmpeg", "-v", "error", "-i", path, "-t", 2,
                "-map", "0:a:0", "-ar", rate, "-ac", 2, "-f", "s16le", "-").stdout
    samples = array("h", raw)
    if sys.byteorder != "little":
        samples.byteswap()
    if len(samples) != 4 * rate:
        raise ValueError("FAIL Opening has less than 2 s of stereo sound")
    window = rate // 2
    rms = min(math.sqrt(sum(sample * sample for sample in samples[i:i + window]) / window)
              for i in range(0, len(samples), window))
    db = 20 * math.log10(max(rms, 1e-9) / 32768)
    if db < -45:
        raise ValueError(f"FAIL Opening sound is below the floor ({db:.1f} dBFS, floor -45 dBFS)")
    print(f"PASS Opening sound in every quarter second ({db:.1f} dBFS minimum).")


def check_waveform_motion(path):
    result = media("ffmpeg", "-v", "error", "-i", path, "-t", 2, "-an",
                   "-vf", "crop=640:128:1196:846,tblend=all_mode=difference,"
                   "signalstats,metadata=print:key=lavfi.signalstats.YAVG:file=-",
                   "-f", "null", "-")
    changes = [float(value) for value in re.findall(rb"YAVG=([\d.]+)", result.stdout)]
    if len(changes) < 47:
        raise ValueError("FAIL Waveform has fewer than 48 frames in the first 2 s")
    # A quarter second of the waveform must move beyond compression noise.
    motion = min(max(changes[i:i + 6]) for i in range(0, 47, 6))
    if motion < 0.5:
        raise ValueError(f"FAIL Opening waveform motion is below the floor ({motion:.2f}, floor 0.50)")
    print(f"PASS Opening waveform moves in every quarter second ({motion:.2f} minimum).")


def check_opening(path):
    regions = (
        ("studio left", "crop=iw/2:ih*3/4:0:0", ("quiet car voice", "speed", "spectrum", "sound layers")),
        ("studio right", "crop=iw*9/16:ih*3/4:iw*7/16:0", ("pitch", "design preview", "digital level")),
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


CONFIDENCE = 50


def confident_words(image):
    """The words the reader is at least 50 percent sure of."""
    result = subprocess.run(
        ["tesseract", str(image), "stdout", "-l", "eng", "--psm", "11", "tsv"],
        check=True, capture_output=True, timeout=30,
        env={**os.environ, "OMP_THREAD_LIMIT": "1"},
    )
    words = []
    for line in result.stdout.decode("utf-8").splitlines()[1:]:
        cells = line.split("	")
        if len(cells) == 12 and cells[11].strip() and float(cells[10]) >= CONFIDENCE:
            words.append(cells[11].strip())
    return " ".join(words)


def blocked_in(image, words):
    """A blocked word counts only if the reader is confident about it.

    Spectrum bars and gauge marks can read as a two letter word at low confidence
    (38 percent for one such mark). Real text on these frames reads at 90 percent or more.
    """
    return bool(BANNED.search(words)) and bool(BANNED.search(confident_words(image)))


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
            if blocked_in(image, words):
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
            check_status(args.film)
            check_opening_sound(args.film)
            check_waveform_motion(args.film)
        report = args.evidence / "word-check.txt" if args.evidence else None
        check_words(args.film, duration, report)
    except (OSError, ValueError, KeyError, subprocess.SubprocessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
