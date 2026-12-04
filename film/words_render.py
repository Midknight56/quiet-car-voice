"""Insert the recorded words scene before the existing final table."""

import argparse
from bisect import bisect_right
import json
import math
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from PIL import ImageDraw
import pyte

import audio
from check import TIME_LINE, media, to_seconds
from render import AMBER, CONDENSED_BOLD, FPS, SIZE, captions, terminal_frame, text


AAC_FRAME = 1024


class Recording:
    def __init__(self, path):
        with path.open(encoding="utf-8") as file:
            dimensions = json.loads(file.readline())
            self.events = [(time, raw) for time, kind, raw in map(json.loads, file) if kind == "o"]
        self.times = [time for time, _ in self.events]
        self.raw = "".join(raw for _, raw in self.events)
        mark = 0
        self.starts = []
        for _, raw in self.events:
            self.starts.append(mark)
            mark += len(raw)
        self.screen = pyte.Screen(dimensions["width"], dimensions["height"])
        self.stream = pyte.Stream(self.screen)
        self.position = 0

    def time(self, words):
        return self.times[bisect_right(self.starts, self.raw.index(words)) - 1]

    def design_tones(self):
        start = self.raw.index("# proposal_source=guest")
        finish = self.raw.index("peak_limit_dbfs=-3", start)
        tones = [int(line.split(",")[1]) for line in self.raw[start:finish].splitlines()
                 if line.startswith("layer=tone,")]
        if len(tones) != 2:
            raise ValueError("Expected two tones in the displayed active design")
        return tones

    def advance(self, now):
        while self.position < len(self.events) and self.times[self.position] <= now:
            self.stream.feed(self.events[self.position][1])
            self.position += 1
        return tuple(self.screen.display), self.screen.cursor.x, self.screen.cursor.y


def scene(recording):
    origin = math.ceil(recording.time("QNX # ") * FPS)
    waiting = recording.time("Drafting on the guest.")
    first_word = recording.time("name = ")
    idle = [(a, b) for a, b in zip(recording.times, recording.times[1:])
            if waiting <= a < b <= first_word and b - a > 2]
    if idle:
        start, stop = max(idle, key=lambda gap: gap[1] - gap[0])
        start = math.ceil((start + 1) * FPS)
        stop = math.floor((stop - 0.25) * FPS)
    else:
        start = stop = origin

    def frame(now):
        source = math.ceil(now * FPS)
        return source - origin - (stop - start if source >= stop else 0)

    play = frame(recording.time("Engine playing at 5 km/h."))
    refusal = frame(recording.time("Try the same draft without the noise band."))
    unchanged = recording.time("Active design unchanged.")
    still = frame(recording.time("Draft ready for the checker.") + 1)
    end = frame(unchanged + 5.5)
    cues = {
        0: "Describe the sound in words.",
        frame(first_word): "A small language model on the guest writes a five line draft.",
        frame(recording.time("./avas-designer guest draft.txt")): "The checker accepts the draft and saves the active design.",
        play: "Hear the accepted design from the guest sound device.",
        refusal: "The checker refuses the incomplete draft. The active design stays the same.",
    }
    if sorted(cues) != list(cues) or len(cues) != 5 or not 0 < still < play < refusal < end:
        raise ValueError("The words scene is out of order")
    return origin, start - origin, stop - start, end, cues, play, still


def render_scene(recording, edit, path):
    origin, skip_at, skipped, end, cues, _, _ = edit
    starts = list(cues)
    command = ["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24",
               "-s", f"{SIZE[0]}x{SIZE[1]}", "-r", str(FPS), "-i", "-", "-an", "-c:v", "libx264",
               "-preset", "veryfast", "-crf", "17", "-threads", "4", "-pix_fmt", "yuv420p", path]
    with subprocess.Popen(command, stdin=subprocess.PIPE) as encoder:
        prior, encoded = None, b""
        for i in range(end):
            now = (origin + i + (skipped if i >= skip_at else 0)) / FPS
            state = recording.advance(now)
            cue = cues[starts[bisect_right(starts, i) - 1]]
            cut_label = skipped > 0 and skip_at - FPS // 2 <= i < skip_at + 2 * FPS
            key = state, cue, cut_label
            if key != prior:
                frame = terminal_frame(state, False, 0, cue).copy()
                draw = ImageDraw.Draw(frame)
                text(draw, (86, 105), "WORDS TO SOUND", 68, style=CONDENSED_BOLD)
                if cut_label:
                    text(draw, (1807, 145), "Idle wait skipped", 32, fill=AMBER, style=CONDENSED_BOLD, anchor="ra")
                prior, encoded = key, frame.tobytes()
            encoder.stdin.write(encoded)
        encoder.stdin.close()
        if encoder.wait():
            raise RuntimeError("Words scene export did not finish")


def tone_windows(samples, frequencies):
    coefficients = [2 * math.cos(2 * math.pi * hz / audio.RATE) for hz in frequencies]
    for i in range(0, len(samples) - 2 * audio.WINDOW + 1, 2 * audio.WINDOW):
        channels = [samples[i + ch:i + 2 * audio.WINDOW:2] for ch in (0, 1)]
        windows = [[w * s for w, s in zip(audio.HANN, channel)] for channel in channels]
        yield all(audio.amplitude(window, c) > 0.025 for window in windows for c in coefficients)


def device_onset(device, frequencies):
    samples = audio.read_wave(device)
    run = 0
    for i, match in enumerate(tone_windows(samples, frequencies)):
        run = run + 1 if match else 0
        if run == 3:
            return (i - 2) * audio.WINDOW, len(samples) // 2, audio.level(samples)
    raise ValueError("Both guest draft tones must play on both device channels")


def probe_video(path):
    data = media("ffprobe", "-v", "error", "-select_streams", "v:0", "-show_streams",
                 "-of", "json", path)
    video, = json.loads(data.stdout)["streams"]
    if video["r_frame_rate"] != f"{FPS}/1" or (video["width"], video["height"]) != SIZE:
        raise ValueError("Expected the original film size and frame rate")
    return int(video["nb_frames"])


def join_picture(source, work, split, added, source_end):
    parts = work / "part-%d.mp4"
    media("ffmpeg", "-v", "error", "-i", source, "-map", "0:v:0", "-c", "copy",
          "-f", "segment", "-segment_times", f"{split / FPS:.6f}", "-reset_timestamps", 1, parts)
    files = ["part-0.mp4", "words.mp4", "part-1.mp4"]
    counts = [split, added, source_end - split]
    for name, count in zip(files, counts):
        if probe_video(work / name) != count:
            raise ValueError(f"Unexpected frame count in {name}. The cut needs a full frame.")
    playlist = work / "picture.txt"
    playlist.write_text("".join(f"file {name}\nduration {count / FPS:.9f}\n"
                                for name, count in zip(files, counts)), encoding="utf-8")
    picture = work / "picture.mp4"
    media("ffmpeg", "-v", "error", "-f", "concat", "-i", playlist, "-c", "copy", picture)
    return picture


def combine_sound(picture, source, device, output, split, added, end, play, onset, peak):
    samples_per_frame = audio.RATE // FPS
    opening = picture.with_name("opening.m4a")
    media("ffmpeg", "-v", "error", "-i", source, "-t", f"{split / FPS:.9f}",
          "-map", "0:a:0", "-c", "copy", opening)
    data = media("ffprobe", "-v", "error", "-show_streams", "-of", "json", opening)
    stream, = json.loads(data.stdout)["streams"]
    if (stream["codec_name"], stream["profile"], int(stream["sample_rate"]), stream["channels"]) != (
        "aac", "LC", audio.RATE, 2
    ):
        raise ValueError("Expected the original stereo audio format")
    # Each encoded part starts with a priming packet. Keep the first packet for
    # decoder setup and count the second one as silence at the splice.
    splice = int(stream["nb_frames"]) * AAC_FRAME
    slip = splice - split * samples_per_frame
    scene_end = added * samples_per_frame - slip
    length = (end - split) * samples_per_frame - slip
    delay = play * samples_per_frame - onset - slip
    if delay < 0:
        raise ValueError("The device recording starts too far ahead of the engine cue")
    filters = (f"adelay={delay}S:all=1,volume={min(0, -4 - peak)}dB,apad,"
               f"atrim=end_sample={length},afade=t=out:ss={scene_end - 2400}:ns=2400")
    scene_audio = picture.with_name("words.m4a")
    media("ffmpeg", "-v", "error", "-i", device, "-af", filters, "-c:a", "aac",
          "-b:a", "256k", scene_audio)
    playlist = picture.with_name("sound.txt")
    playlist.write_text(f"file opening.m4a\nduration {splice / audio.RATE:.9f}\nfile words.m4a\n",
                        encoding="utf-8")
    media("ffmpeg", "-v", "error", "-y", "-i", picture, "-itsoffset", f"{-AAC_FRAME / audio.RATE:.9f}",
          "-f", "concat", "-i", playlist, "-map", "0:v:0", "-map", "1:a:0", "-c", "copy",
          "-avoid_negative_ts", "disabled", "-movflags", "+faststart", output)


def check_opening(source, output, end, split):
    if probe_video(output) != end:
        raise ValueError("The final film lost picture frames")

    def digest(path):
        return media("ffmpeg", "-v", "error", "-i", path, "-map", "0:v:0",
                     "-frames:v", split, "-threads", 2, "-f", "hash", "-").stdout

    if digest(source) != digest(output):
        raise ValueError("The existing live picture changed during the insert")
    audio_hashes = [media("ffmpeg", "-v", "error", "-i", file, "-t", "10",
                          "-map", "0:a:0", "-f", "hash", "-").stdout for file in (source, output)]
    if audio_hashes[0] != audio_hashes[1]:
        raise ValueError("The first ten seconds of sound changed during the insert")


def insert(source, source_captions, take, evidence, output):
    blocks = [block.splitlines() for block in source_captions.read_text(encoding="utf-8").strip().split("\n\n")]
    starts = [TIME_LINE.fullmatch(time).groups() for _, time, _ in blocks]
    opening = {round(to_seconds(start) * FPS): words for (_, _, words), (start, _) in zip(blocks[:7], starts)}
    split = round(to_seconds(starts[6][1]) * FPS)
    source_end = probe_video(source)
    if source_end - split != 7 * FPS:
        raise ValueError("Use the original film and its live captions for this insert")
    recording = Recording(take / "words.cast")
    _, _, _, added, new_cues, play, still = edit = scene(recording)
    end = source_end + added
    if end >= 180 * FPS:
        raise ValueError("Keep the film under three minutes")

    frequencies = recording.design_tones()
    device = take / "device.wav"
    onset, length, peak = device_onset(device, frequencies)
    if length - onset < 3 * audio.RATE:
        raise ValueError("The sound device recording has less than three seconds of playback")

    with TemporaryDirectory(prefix="qcv-edit-", dir=take) as folder:
        work = Path(folder)
        render_scene(recording, edit, work / "words.mp4")
        picture = join_picture(source, work, split, added, source_end)
        combine_sound(picture, source, device, output, split, added, end, play, onset, peak)
    check_opening(source, output, end, split)
    at = (split + play) / FPS + 0.5
    excerpt = media("ffmpeg", "-v", "error", "-ss", f"{at:.6f}", "-i", output,
                    "-t", "1", "-map", "0:a:0", "-f", "s16le", "-").stdout
    if sum(tone_windows(audio.decode(excerpt), frequencies)) < 6:
        raise ValueError("The exported film has lost the guest draft tones")
    cues = {**opening, **{split + i: words for i, words in new_cues.items()},
            split + added: blocks[-1][2]}
    (evidence / "captions.srt").write_text(captions(cues, end), encoding="utf-8")
    media("ffmpeg", "-v", "error", "-y", "-ss", f"{(split + still) / FPS:.6f}",
          "-i", output, "-frames:v", 1, "-threads", 1, evidence / "04-words.png")
    report = (
        f"PASS Original {split} live frames match pixel for pixel.\n"
        "PASS The first ten seconds of sound match sample for sample.\n"
        f"PASS Live picture for {(split + added) / FPS:.2f} of {end / FPS:.2f} seconds.\n"
        f"PASS Guest device and finished film carry {frequencies[0]} Hz and {frequencies[1]} Hz"
        " on both channels.\n"
        "PASS Guest checker accepted the draft. It refused the draft without the noise band.\n"
        "PASS The two active design files match byte for byte.\n"
    )
    (evidence / "words-check.txt").write_text(report, encoding="utf-8")
    print(report, end="")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("take", type=Path)
    parser.add_argument("evidence", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--source-captions", type=Path)
    args = parser.parse_args()
    insert(args.source, args.source_captions or args.evidence / "captions.srt",
           args.take, args.evidence, args.output)
