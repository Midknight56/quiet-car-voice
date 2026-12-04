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
# A car dashboard at night: black page, signal red, amber readouts, condensed type.
BG = "#0b0b0d"
PANEL = "#17171b"
BLACK = "#000000"
INK = "#f2f2f2"
MUTED = "#b4b4bb"
ACCENT = "#ff3b30"
AMBER = "#ff9f0a"
LINE = "#34343b"
CONDENSED = "Condensed"
CONDENSED_BOLD = "CondensedBold"
CONDENSED_FILES = {CONDENSED: "DejaVuSansCondensed", CONDENSED_BOLD: "DejaVuSansCondensed-Bold"}
UBUNTU = Path("/usr/share/fonts/truetype/ubuntu/Ubuntu[wdth,wght].ttf")
SCALE = 1.5
STUDIO_BOX = (48, 30, 1872, 822)
STRIP = (806, 982)


@lru_cache
def font(size, name="DejaVuSans"):
    if name in CONDENSED_FILES and UBUNTU.exists():
        # The studio page uses the Ubuntu face at its narrowest width, so the cards use it too.
        face = ImageFont.truetype(str(UBUNTU), size)
        face.set_variation_by_name("Condensed Bold" if name == CONDENSED_BOLD else "Condensed")
        return face
    return ImageFont.truetype(str(FONT / f"{CONDENSED_FILES.get(name, name)}.ttf"), size)


def text(draw, xy, words, size, fill=INK, style="DejaVuSans", anchor=None):
    draw.text(xy, words, font=font(size, style), fill=fill, anchor=anchor)


def base():
    return Image.new("RGB", SIZE, BG)


def caption_frame(frame, words):
    if words:
        draw = ImageDraw.Draw(frame)
        draw.rectangle((0, 990, 1920, 1080), fill=BLACK)
        draw.line((0, 990, 1920, 990), fill=ACCENT, width=3)
        text(draw, (960, 1035), words, 38, style=CONDENSED, anchor="mm")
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
        text(draw, (86, 105), title, 76, style=CONDENSED_BOLD)
    # A real QNX screen is black with light text, so the terminal stays black.
    draw.rounded_rectangle((64, 217, 1856, 949), 12, fill=BLACK, outline=LINE, width=2)
    if guests:
        label = f"QEMU test machine  |  {guests} active guests"
        text(draw, (1807, 252), label, 34, fill=AMBER, style=CONDENSED, anchor="ra")
    for index, line in enumerate(lines):
        text(draw, (100, 296 + index * 34), line, 31, style="DejaVuSansMono", anchor="la")
    x = 100 + round(cursor_x * font(31, "DejaVuSansMono").getlength("M"))
    y = 296 + cursor_y * 34
    draw.rectangle((x, y + 24, x + 15, y + 27), fill=AMBER)
    return caption_frame(frame, caption)


@lru_cache(maxsize=4)
def studio_crop(path, box):
    with Image.open(path) as raw:
        # The capture hides the studio's file capture row. The film uses the
        # separate device recording and its waveform.
        return raw.copy() if box is None else raw.crop(box)


@lru_cache(maxsize=4)
def studio_frame(path, wide, caption, bottom):
    page = studio_crop(path, None)
    if wide:
        page = page.crop((0, 0, page.width, bottom))
    box = (1800, 930) if wide else (1290, 945)
    page = ImageOps.contain(page, box, Image.Resampling.LANCZOS)
    frame = base()
    x = (SIZE[0] - page.width) // 2 if wide else 505
    y = (988 - page.height) // 2
    draw = ImageDraw.Draw(frame)
    draw.rectangle((x - 2, y - 2, x + page.width + 2, y + page.height + 2), outline=LINE, width=2)
    frame.paste(page, (x, y))
    if not wide:
        text(draw, (84, 395), "QUIET CAR", 76, style=CONDENSED_BOLD)
        text(draw, (84, 470), "VOICE", 76, style=CONDENSED_BOLD)
        draw.line((85, 570, 212, 570), fill=ACCENT, width=5)
    return caption_frame(frame, caption)


@lru_cache(maxsize=4)
def opening_studio(path, bottom):
    x0, y0, x1, y1 = STUDIO_BOX
    if bottom > y1:
        raise ValueError("The studio layout is taller than the opening picture. The sound layers row would be cut.")
    page = studio_crop(path, (x0, y0, x1, bottom))
    return ImageOps.contain(page, (1824, 792), Image.Resampling.LANCZOS)


def opening_frame(path, state, samples, sample_end, caption, bottom):
    frame = base()
    page = opening_studio(path, bottom)
    frame.paste(page, ((SIZE[0] - page.width) // 2, 6))
    draw = ImageDraw.Draw(frame)
    top, bottom = STRIP
    draw.rounded_rectangle((64, top, 1158, bottom), 10, fill=BLACK, outline=LINE, width=2)
    draw.rounded_rectangle((1174, top, 1856, bottom), 10, fill=BLACK, outline=LINE, width=2)
    text(draw, (86, top + 6), "Guest terminal", 25, fill=AMBER, style=CONDENSED_BOLD)
    text(draw, (1196, top + 6), "Guest sound waveform", 25, fill=AMBER, style=CONDENSED_BOLD)

    lines, cursor_x, cursor_y = state
    first = max(0, cursor_y - 4)
    for row, line in enumerate(lines[first:first + 5]):
        text(draw, (86, top + 40 + 24 * row), line, 22, style="DejaVuSansMono")
    cursor = 86 + round(cursor_x * font(22, "DejaVuSansMono").getlength("M"))
    y = top + 65 + 24 * (cursor_y - first)
    draw.line((cursor, y, cursor + 10, y), fill=AMBER, width=2)

    left, right, middle = 1196, 1834, top + 102
    draw.line((left, middle, right, middle), fill=LINE, width=2)
    # Plot 25 ms from the left channel on the soundtrack's sample clock.
    # The soundtrack is padded with silence outside the source recording.
    window = audio.RATE // 40
    points = []
    for x in range(left, right + 1):
        sample = 2 * (sample_end - window + (x - left) * window // (right - left + 1))
        value = samples[sample] if 0 <= sample < len(samples) else 0
        height = max(-62, min(62, round(62 * value / 16384)))
        points.append((x, middle - height))
    draw.line(points, fill=AMBER, width=2)
    return caption_frame(frame, caption)


def pitch(pairs):
    return " and ".join(f"{left} Hz" if left == right else f"{left} and {right} Hz"
                        for left, right in pairs)


def table_frame(measurements, record, caption):
    frame = base()
    draw = ImageDraw.Draw(frame)
    text(draw, (136, 84), "QUIET CAR VOICE", 36, fill=ACCENT, style=CONDENSED_BOLD)
    text(draw, (136, 143), "MEASURED IN THIS RUN", 76, style=CONDENSED_BOLD)
    text(draw, (140, 226), "QEMU test machine", 29, fill=MUTED, style=CONDENSED)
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
        draw.rectangle((136, y + 24, 142, y + 64), fill=ACCENT)
        text(draw, (164, y + 44), label, 36, style=CONDENSED, anchor="lm")
        text(draw, (1776, y + 44), value, 37, fill=AMBER, style=CONDENSED_BOLD, anchor="rm")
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
    # The studio shows 5 km/h a moment after the slider command. Takes made before the
    # capture stamped that moment get 0.3 s after the slider command, which clears the page update.
    settled = events.get("speed_5", events["glass_5"] + 0.3)
    # Start on the first screenshot taken after the page showed 5 km/h.
    settled = next((moment for moment in record["frames"] if moment >= settled), settled)
    origin = math.ceil(max(events["glass_5"], settled, onsets["glass_5"] - offset + audio.STEP) * FPS) / FPS
    times = record["frames"]
    # Crop the studio below its sound layers row. Takes made before the capture measured it use fixed sizes.
    layers_bottom = record.get("layout", {}).get("layers_bottom")
    bottom = math.ceil(layers_bottom * SCALE) + 4 if layers_bottom else 822
    wide_bottom = bottom if layers_bottom else 960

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
                                    samples, source + i * audio.RATE // FPS, caption, bottom)
            elif takeover <= i < live:
                yield terminal_frame(terminal.advance(time), "GUARD TAKEOVER", record["guests"], caption)
            elif i < takeover:
                yield studio_frame(studio_path(time), i >= drive, caption, wide_bottom)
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
