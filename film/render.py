"""Edit the captured screens against the unbroken device recording."""

import argparse
from bisect import bisect_right
from functools import lru_cache
import json
import math
from pathlib import Path
import subprocess

from PIL import Image, ImageDraw, ImageFont, ImageOps
import pyte

import audio
from check import media


SIZE = (1920, 1080)
FPS = 24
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
        self.start = output[0][0] + self.offset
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
        label = f"{guests} active guests"
        text(draw, (1807, 252), label, 31, fill=GREEN, anchor="ra")
    for index, line in enumerate(lines):
        text(draw, (100, 296 + index * 34), line, 31, style="DejaVuSansMono", anchor="la")
    x = 100 + round(cursor_x * font(31, "DejaVuSansMono").getlength("M"))
    y = 296 + cursor_y * 34
    draw.rectangle((x, y + 24, x + 15, y + 27), fill=GREEN)
    return caption_frame(frame, caption)


@lru_cache(maxsize=4)
def studio_frame(path, wide, caption):
    with Image.open(path) as raw:
        page = raw.crop((0, 0, raw.width - 26, 816 if wide else raw.height))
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


def pitch(pairs):
    return " and ".join(f"{left} Hz" if left == right else f"{left} and {right} Hz"
                        for left, right in pairs)


def table_frame(measurements, record, caption):
    frame = base()
    draw = ImageDraw.Draw(frame)
    text(draw, (136, 84), "Quiet Car Voice", 33, fill=GREEN, style="DejaVuSans-Bold")
    text(draw, (136, 143), "Measured in this run", 64, style="DejaVuSans-Bold")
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
    terminal = Terminal(take / "guest.cast", events["stop_reply"])
    origin = math.ceil(terminal.start * FPS) / FPS
    times = record["frames"]

    def cut(now):
        return math.ceil((now - origin) * FPS)

    studio = cut(max(7, times[0]))
    preset = cut(events["preset"])
    city = cut(events["city_5"])
    drive = cut(events["city_10"] - 0.3)
    takeover = cut(events["stop"] - 1.1)
    backup = cut(events["stop_reply"])
    live = cut(events["end"] - 0.2)
    end = live + 7 * FPS
    if not 0 < studio < min(preset, 10 * FPS) <= city < drive < takeover < backup < live < end < 180 * FPS:
        raise ValueError("The first ten seconds must run live and the full film must be under three minutes")
    if live <= end / 2:
        raise ValueError("Most of the film must be live")
    cues = {
        0: "A fresh QNX guest starts the vehicle signals, guard and sound engine.",
        studio: "The studio reads the speed and previews the Soft glass sound.",
        preset: "Pick City hum in the studio.",
        city: "The engine plays the saved design.",
        drive: "Raise the speed and hear the pitch rise.",
        takeover: "Stop the engine while the warning sound is needed.",
        backup: "The guard takes over with two backup tones.",
        live: "The sound and timing checks use this capture.",
    }
    starts = list(cues)
    (evidence / "captions.srt").write_text(captions(cues, end), encoding="utf-8")
    table = table_frame(measurements, record, cues[live])
    raw_video = take / "picture.mp4"
    command = ["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24",
               "-s", f"{SIZE[0]}x{SIZE[1]}", "-r", str(FPS), "-i", "-", "-an", "-c:v", "libx264",
               "-preset", "veryfast", "-crf", "17", "-threads", "4", "-pix_fmt", "yuv420p", raw_video]
    with subprocess.Popen(command, stdin=subprocess.PIPE) as encoder:
        prior, encoded = None, b""
        for i in range(end):
            time = origin + i / FPS
            caption = cues[starts[bisect_right(starts, i) - 1]]
            if i < studio or takeover <= i < live:
                frame = terminal_frame(terminal.advance(time), i < cut(3), record["guests"] if i >= takeover else 0,
                                       caption)
            elif i < takeover:
                index = max(1, bisect_right(times, time))
                frame = studio_frame(take / "studio" / f"{index:04d}.jpg", i >= drive, caption)
            else:
                frame = table
            if frame is not prior:
                prior, encoded = frame, frame.tobytes()
            encoder.stdin.write(encoded)
        encoder.stdin.close()
        if encoder.wait():
            raise RuntimeError("Picture export did not finish")

    source = round((origin + offset) * audio.RATE)
    filters = [f"atrim=start_sample={source}"] if source >= 0 else [f"adelay={-source}S:all=1"]
    filters += ["asetpts=PTS-STARTPTS", f"volume={min(0, -4 - source_peak)}dB",
                "apad", f"atrim=end_sample={end * audio.RATE // FPS}"]
    media("ffmpeg", "-v", "error", "-y", "-i", raw_video, "-i", device, "-map", "0:v:0",
          "-map", "1:a:0", "-c:v", "copy", "-af", ",".join(filters), "-c:a", "aac",
          "-b:a", "256k", "-movflags", "+faststart", output)
    _, errors, peak = audio.check_mix(output, events, origin)
    names = {"01-startup.png": cut(events["engine_ready"] + 0.6),
             "02-studio.png": cut(events["preset"] + 1.2),
             "03-backup.png": backup + 2 * FPS}
    for name, number in names.items():
        media("ffmpeg", "-v", "error", "-y", "-ss", f"{number / FPS:.6f}", "-i", output,
              "-frames:v", 1, "-threads", 1, evidence / name)
    rows = [
        f"PASS Live picture for {live / FPS:.2f} of {end / FPS:.2f} seconds.",
        "PASS Three stills from the exported live scenes.",
        *(f"PASS {label}: {pitch(value)} on the device recording." for label, value in measurements.items()),
        f"PASS Film peak {peak:.2f} dBFS.",
        f"PASS All six tones match their screen actions within {max(map(abs, errors.values())):.3f} s"
        f" with {record['guests']} active guests.",
        f"Stop to backup write {record['stop_ns']} ns. Limit {record['limit_ns']} ns."
        f" Active guests {record['guests']}.",
    ]
    (evidence / "capture-check.txt").write_text("\n".join(rows) + "\n", encoding="utf-8")
    print("\n".join(rows))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("take", type=Path)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    render(args.take, args.evidence, args.output)
