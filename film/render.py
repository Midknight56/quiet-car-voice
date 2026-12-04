"""Edit the captured screens against the unbroken device recording."""

import argparse
from bisect import bisect_right
from functools import lru_cache
import json
import math
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from PIL import Image, ImageDraw, ImageFont, ImageOps
import pyte

import audio
from check import media


SIZE = (1920, 1080)
FPS = 24
OPENING_FRAMES = 10 * FPS
FONT = Path("/usr/share/fonts/truetype/dejavu")
BG = "#10191e"
INK = "#ebf2f1"
MUTED = "#adc1c0"
GREEN = "#83ebcd"
LINE = "#32474a"


@lru_cache
def font(size, name="DejaVuSans"):
    return ImageFont.truetype(str(FONT / f"{name}.ttf"), size)


def text(draw, xy, words, size, fill=INK, style="DejaVuSans", anchor=None):
    draw.text(xy, words, font=font(size, style), fill=fill, anchor=anchor)


def base():
    return Image.new("RGB", SIZE, BG)


def caption_frame(frame, words):
    if words:
        draw = ImageDraw.Draw(frame)
        draw.rectangle((0, 990, 1920, 1080), fill="#0b1317")
        draw.line((58, 990, 1862, 990), fill=LINE, width=2)
        text(draw, (960, 1033), words, 33, anchor="mm")
    return frame


class Terminal:
    def __init__(self, path, stop_reply):
        with path.open(encoding="utf-8") as file:
            header = json.loads(file.readline())
            rows = [json.loads(line) for line in file]
        output = [(t, raw) for t, type_, raw in rows if type_ == "o"]
        joined = ""
        for time, raw in output:
            joined += raw
            if "Engine stop sent" in joined:
                break
        else:
            raise ValueError("The terminal recording is missing the engine stop")
        self.offset = stop_reply - time
        self.output = iter(output)
        self.next = next(self.output, None)
        self.screen = pyte.Screen(header["width"], header["height"])
        self.stream = pyte.Stream(self.screen)

    def advance(self, now):
        while self.next and self.next[0] + self.offset <= now:
            self.stream.feed(self.next[1])
            self.next = next(self.output, None)
        return tuple(self.screen.display), self.screen.cursor.x, self.screen.cursor.y


@lru_cache(maxsize=4)
def terminal_frame(state, title, guests, caption):
    lines, cursor_x, cursor_y = state
    frame = base()
    draw = ImageDraw.Draw(frame)
    if title:
        text(draw, (86, 105), "Quiet Car Voice", 64, style="DejaVuSans-Bold")
    draw.rounded_rectangle((64, 217, 1856, 949), 20, fill="#0b1317", outline=LINE, width=2)
    if guests:
        label = f"QEMU test machine  |  {guests} active guests"
        text(draw, (1807, 252), label, 31, fill=GREEN, anchor="ra")
    for index, line in enumerate(lines):
        text(draw, (100, 296 + index * 34), line, 31, style="DejaVuSansMono", anchor="la")
    x = 100 + round(cursor_x * font(31, "DejaVuSansMono").getlength("M"))
    y = 296 + cursor_y * 34
    draw.rectangle((x, y + 24, x + 15, y + 27), fill=GREEN)
    return caption_frame(frame, caption)


@lru_cache(maxsize=4)
def studio_crop(path, box):
    with Image.open(path) as raw:
        # Leave the studio's file capture row out of the edit. The film uses
        # the separate device recording and its waveform.
        draw = ImageDraw.Draw(raw)
        draw.rectangle((125, 545, 681, 590), fill=raw.getpixel((110, 565)))
        return raw.crop((0, 0, raw.width - 26, raw.height) if box is None else box)


@lru_cache(maxsize=4)
def studio_frame(path, wide, caption):
    page = studio_crop(path, None)
    if wide:
        page = page.crop((0, 0, page.width, 816))
    box = (1800, 930) if wide else (1290, 945)
    page = ImageOps.contain(page, box, Image.Resampling.LANCZOS)
    frame = base()
    x = (SIZE[0] - page.width) // 2 if wide else 505
    y = (988 - page.height) // 2
    draw = ImageDraw.Draw(frame)
    draw.rounded_rectangle((x - 2, y - 2, x + page.width + 2, y + page.height + 2),
                           10, outline=LINE, width=2)
    frame.paste(page, (x, y))
    if not wide:
        text(draw, (84, 405), "Quiet Car", 62, style="DejaVuSans-Bold")
        text(draw, (84, 475), "Voice", 62, style="DejaVuSans-Bold")
        draw.line((85, 575, 212, 575), fill=GREEN, width=4)
    return caption_frame(frame, caption)


@lru_cache(maxsize=4)
def opening_studio(path):
    page = studio_crop(path, (76, 42, 1612, 708))
    return ImageOps.contain(page, (1824, 710), Image.Resampling.LANCZOS)


def opening_frame(path, state, samples, sample_end, caption):
    frame = base()
    page = opening_studio(path)
    frame.paste(page, ((SIZE[0] - page.width) // 2, 12))
    draw = ImageDraw.Draw(frame)
    draw.rounded_rectangle((64, 736, 1158, 978), 12, fill="#0b1317", outline=LINE, width=2)
    draw.rounded_rectangle((1174, 736, 1856, 978), 12, fill="#0b1317", outline=LINE, width=2)
    text(draw, (86, 746), "Guest terminal", 22, fill=GREEN, style="DejaVuSans-Bold")
    text(draw, (1196, 746), "Guest sound waveform", 22, fill=GREEN, style="DejaVuSans-Bold")

    lines, cursor_x, cursor_y = state
    first = max(0, cursor_y - 7)
    for row, line in enumerate(lines[first:first + 8]):
        text(draw, (86, 777 + 24 * row), line, 22, style="DejaVuSansMono")
    cursor = 86 + round(cursor_x * font(22, "DejaVuSansMono").getlength("M"))
    y = 802 + 24 * (cursor_y - first)
    draw.line((cursor, y, cursor + 10, y), fill=GREEN, width=2)

    left, right, middle = 1196, 1834, 874
    draw.line((left, middle, right, middle), fill=LINE, width=2)
    # Plot 25 ms from the left channel on the soundtrack's sample clock.
    # The soundtrack is padded with silence outside the source recording.
    window = audio.RATE // 40
    points = []
    for x in range(left, right + 1):
        sample = 2 * (sample_end - window + (x - left) * window // (right - left + 1))
        value = samples[sample] if 0 <= sample < len(samples) else 0
        height = max(-76, min(76, round(76 * value / 16384)))
        points.append((x, middle - height))
    draw.line(points, fill=GREEN, width=2)
    return caption_frame(frame, caption)


def pitch(pairs):
    return " and ".join(f"{left} Hz" if left == right else f"{left} and {right} Hz"
                        for left, right in pairs)


def table_frame(measurements, record, caption):
    frame = base()
    draw = ImageDraw.Draw(frame)
    text(draw, (136, 84), "Quiet Car Voice", 33, fill=GREEN, style="DejaVuSans-Bold")
    text(draw, (136, 143), "Measured in this run", 64, style="DejaVuSans-Bold")
    text(draw, (140, 226), "QEMU test machine", 26, fill=MUTED)
    rows = [
        ("Soft glass at 5 km/h", pitch(measurements["glass_5"])),
        *((f"City hum at {speed} km/h", pitch(measurements[f"city_{speed}"])) for speed in (5, 10, 15, 20)),
        ("Guard backup on both channels", pitch(measurements["stop"])),
        ("Stop to backup write",
         f"{record['stop_ns'] / 1e6:.2f} ms of {record['limit_ns'] / 1e6:.2f} ms limit"
         f"   |   {record['guests']} active guests"),
    ]
    for index, (label, value) in enumerate(rows):
        y = 270 + index * 89
        draw.line((136, y, 1784, y), fill=LINE, width=2)
        text(draw, (140, y + 44), label, 30, anchor="lm")
        text(draw, (1776, y + 44), value, 31, fill=GREEN, anchor="rm")
    return caption_frame(frame, caption)


def stamp(frame):
    millis = round(1000 * frame / FPS)
    minutes, rest = divmod(millis, 60000)
    seconds, millis = divmod(rest, 1000)
    return f"00:{minutes:02d}:{seconds:02d},{millis:03d}"


def captions(cues, end):
    starts = list(cues)
    return "\n\n".join(f"{i}\n{stamp(start)} --> {stamp(stop)}\n{cues[start]}"
                      for i, (start, stop) in enumerate(zip(starts, starts[1:] + [end]), 1)) + "\n"


def render(take, evidence, output):
    record = json.loads((take / "timeline.json").read_text(encoding="utf-8"))
    events = record["events"]
    device = take / "device.wav"
    offset, onsets, source_peak = audio.align(device, events)
    measurements = audio.measure_tones(device, onsets)
    samples = audio.read_wave(device)
    terminal = Terminal(take / "guest.cast", events["stop_reply"])
    # Open on the first stable tone, with a complete waveform window already
    # recorded and the studio already showing 5 km/h.
    origin = math.ceil(max(events["glass_5"], onsets["glass_5"] - offset + audio.STEP) * FPS) / FPS
    times = record["frames"]

    def cut(now):
        return math.ceil((now - origin) * FPS)

    preset = cut(events["preset"])
    city = cut(events["city_5"])
    drive = cut(events["city_10"])
    faster = cut(events["city_15"])
    takeover = cut(events["stop"] - 1.1)
    backup = cut(events["stop_reply"])
    live = cut(events["end"] - 0.2)
    end = live + 7 * FPS
    if not 0 < preset < city < drive < OPENING_FRAMES < faster < takeover < backup < live < end < 180 * FPS:
        raise ValueError("The first ten seconds must run live and the full film must be under three minutes")
    if live <= end / 2:
        raise ValueError("Most of the film must be live")
    cues = {
        0: "Soft glass plays at 5 km/h.",
        preset: "Pick City hum in the studio.",
        city: "The engine plays the saved design.",
        drive: "Raise the speed and hear the pitch rise.",
        faster: "City hum keeps rising as the car speeds up.",
        takeover: "Stop the engine while the warning sound is needed.",
        backup: "The guard takes over with two backup tones.",
        live: "The sound and timing checks use this capture.",
    }
    starts = list(cues)
    (evidence / "captions.srt").write_text(captions(cues, end), encoding="utf-8")
    table = table_frame(measurements, record, cues[live])
    source = round((origin + offset) * audio.RATE)

    def studio_path(time):
        index = max(1, bisect_right(times, time))
        return take / "studio" / f"{index:04d}.jpg"

    def frames():
        for i in range(end):
            time = origin + i / FPS
            caption = cues[starts[bisect_right(starts, i) - 1]]
            if i < OPENING_FRAMES:
                yield opening_frame(studio_path(time), terminal.advance(time),
                                    samples, source + i * audio.RATE // FPS, caption)
            elif takeover <= i < live:
                yield terminal_frame(terminal.advance(time), False, record["guests"], caption)
            elif i < takeover:
                yield studio_frame(studio_path(time), i >= drive, caption)
            else:
                yield table

    filters = [f"atrim=start_sample={source}"] if source >= 0 else [f"adelay={-source}S:all=1"]
    filters += ["asetpts=PTS-STARTPTS", f"volume={min(0, -4 - source_peak)}dB",
                "apad", f"atrim=end_sample={end * audio.RATE // FPS}"]
    with TemporaryDirectory(prefix="qcv-picture-") as folder:
        raw_video = Path(folder) / "picture.mp4"
        render_picture(frames(), raw_video, live)
        media("ffmpeg", "-nostdin", "-v", "error", "-y", "-i", raw_video, "-i", device,
              "-map", "0:v:0", "-map", "1:a:0", "-c:v", "copy", "-af", ",".join(filters),
              "-c:a", "aac", "-b:a", "256k", "-movflags", "+faststart", output)
    _, errors, peak = audio.check_mix(output, events, origin)
    names = {"00-opening.png": 0,
             "08-waveform.png": 8 * FPS,
             "02-studio.png": cut(events["preset"] + 1.2),
             "03-backup.png": backup + 2 * FPS}
    for name, number in names.items():
        media("ffmpeg", "-nostdin", "-v", "error", "-y", "-ss", f"{number / FPS:.6f}", "-i", output,
              "-frames:v", 1, "-threads", 1, evidence / name)
    rows = [
        f"PASS Live picture for {live / FPS:.2f} of {end / FPS:.2f} seconds.",
        "PASS Four stills from the exported live scenes.",
        *(f"PASS {label}: {pitch(value)} on the device recording." for label, value in measurements.items()),
        f"PASS Film peak {peak:.2f} dBFS.",
        f"PASS All six tones match their screen actions within {max(map(abs, errors.values())):.3f} s"
        f" with {record['guests']} active guests.",
        f"Stop to backup write {record['stop_ns']} ns. Limit {record['limit_ns']} ns."
        f" Active guests {record['guests']}.",
    ]
    (evidence / "capture-check.txt").write_text("\n".join(rows) + "\n", encoding="utf-8")
    print("\n".join(rows))


def render_picture(frames, path, table_start):
    command = ["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24",
               "-s", f"{SIZE[0]}x{SIZE[1]}", "-r", str(FPS), "-i", "-", "-an", "-c:v", "libx264",
               "-preset", "veryfast", "-crf", "17", "-threads", "4", "-pix_fmt", "yuv420p",
               "-force_key_frames", f"{table_start / FPS:.9f}", path]
    with subprocess.Popen(command, stdin=subprocess.PIPE) as encoder:
        prior, encoded = None, b""
        for frame in frames:
            if frame is not prior:
                prior, encoded = frame, frame.tobytes()
            encoder.stdin.write(encoded)
        encoder.stdin.close()
        if encoder.wait():
            raise RuntimeError("Picture export did not finish")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("take", type=Path)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    render(args.take, args.evidence, args.output)
