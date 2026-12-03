import io
import json
import math
import re
import sys
import unittest
from collections import Counter
from decimal import Decimal
from pathlib import Path


NUMBER = r"[0-9]{1,5}(?:\.[0-9]{1,2})?"
FREQ = rf"({NUMBER})"
LEVEL = rf"(-{NUMBER})"
DRAFT = re.compile(
    r"name = [A-Za-z]+(?: [A-Za-z]+){0,4}\n"
    rf"tone1 = {FREQ} Hz, level {LEVEL} dB\n"
    rf"tone2 = {FREQ} Hz, level {LEVEL} dB\n"
    rf"noise_band = {FREQ} to {FREQ} Hz, level {LEVEL} dB\n"
    rf"pitch_per_kmh = {FREQ} %\n?"
)
CUES = {
    "tone1 lower": {"low", "deep", "warm"},
    "tone2 higher": {"bright", "glass", "glassy", "silver", "whistle"},
    "noise louder or wider": {"airy", "hiss", "rush"},
    "pitch smaller": {"calm"},
    "pitch larger": {"eager"},
}

# These are the individual numeric limits of a draft under the UN R138 profile.
# The checker also tests how the fields interact as speed changes.
FREQ_MIN, FREQ_MAX = Decimal("0.01"), Decimal("21428.57")
LEVEL_MIN, LEVEL_MAX = Decimal("-99999.99"), Decimal("-1.50")
PITCH_MIN, PITCH_MAX = Decimal("0.80"), Decimal("20.00")
FREQ_MIDDLE = (FREQ_MIN + FREQ_MAX) / 2
LEVEL_MIDDLE = (LEVEL_MIN + LEVEL_MAX) / 2
WIDTH_MIDDLE = (FREQ_MIN + (FREQ_MAX - FREQ_MIN)) / 2
PITCH_MIDDLE = (PITCH_MIN + PITCH_MAX) / 2


def draft_values(raw):
    decoded = json.loads(raw).replace("\r\n", "\n")
    draft = DRAFT.fullmatch(decoded.removesuffix(" [end of text]\n\n\n"))
    return tuple(map(Decimal, draft.groups())) if draft else ()


def directions(values):
    tone1, _, tone2, _, noise_low, noise_high, noise_level, pitch = values
    return {
        "tone1 lower": tone1 < FREQ_MIDDLE,
        "tone2 higher": tone2 > FREQ_MIDDLE,
        "noise louder or wider": noise_level > LEVEL_MIDDLE or noise_high - noise_low > WIDTH_MIDDLE,
        "pitch smaller": pitch < PITCH_MIDDLE,
        "pitch larger": pitch > PITCH_MIDDLE,
    }


MID_BANDS = ("630", "800", "1000", "1250", "1600", "2000", "2500", "3150", "4000", "5000")
HIGH_BANDS = ("3150", "4000", "5000", "6300", "8000", "10000", "12500", "16000", "20000")
RESULT_HEADER = (
    "seed", "request", "decision", "reason", "active design", "engine",
    "attempts", "draft", "capture readings",
)


def measured_directions(pitch, slope, bands):
    def level(band):
        return bands.get(band, -math.inf)

    return {
        "tone1 lower": 0 < pitch < 500,
        "tone2 higher": any(level(band) >= -35 for band in HIGH_BANDS),
        "noise louder or wider": any(
            all(level(band) >= -42 for band in MID_BANDS[start:start + 3])
            for start in range(len(MID_BANDS) - 2)
        ),
        "pitch smaller": 0 < slope < 2,
        "pitch larger": 4 <= slope < math.inf,
    }


def readings(row):
    parts = row["capture readings"].split(",")
    pitch, fast_pitch, slope = map(float, parts[:3])
    bands = dict(item.split("=") for item in parts[3:])
    expected_bands = dict.fromkeys((*MID_BANDS, *HIGH_BANDS))
    if len(parts) != 3 + len(expected_bands) or bands.keys() != expected_bands.keys():
        raise ValueError("missing or duplicate measurement bands")
    for value in (pitch, fast_pitch):
        if not (math.isnan(value) or 0 < value <= 24000):
            raise ValueError("invalid pitch reading")
    if math.isfinite(pitch) and math.isfinite(fast_pitch):
        if not math.isclose((fast_pitch / pitch - 1) * 100 / 15, slope, abs_tol=0.001):
            raise ValueError("slope does not match the two pitch readings")
    elif not math.isnan(slope):
        raise ValueError("slope requires two pitch readings")
    bands = {key: float(value) for key, value in bands.items()}
    if not all(value <= 0 for value in bands.values()):
        raise ValueError("invalid band reading")
    return measured_directions(pitch, slope, bands)


def score_rows(rows):
    header = next(rows).rstrip("\n").split("\t")
    designs = set()
    details = []
    matches = 0
    measured_matches = 0
    measured = 0
    for line in rows:
        if not line.strip():
            break
        row = dict(zip(header, line.rstrip("\n").split("\t"), strict=True))
        values = draft_values(row["draft"])
        if values:
            designs.add(values)
        words = set(re.findall(r"[a-z]+", row["request"].lower()))
        cues = [direction for direction, triggers in CUES.items() if words & triggers]
        seed = int(row["seed"])
        if seed > 45 or not cues:
            continue
        if values:
            checks = directions(values)
            matched = all(checks[cue] for cue in cues)
            matches += matched
            answers = ", ".join(f"{cue} {'yes' if checks[cue] else 'no'}" for cue in cues)
            detail = f"cue seed {seed}: {'match' if matched else 'miss'} ({answers})"
        else:
            detail = f"cue seed {seed}: miss (incomplete draft)"
        if "capture readings" in row:
            if row["decision"] == "accepted":
                measured += 1
                checks = readings(row)
                matched = all(checks[cue] for cue in cues)
                measured_matches += matched
                answers = ", ".join(f"{cue} {'yes' if checks[cue] else 'no'}" for cue in cues)
                detail += f"; measured {'match' if matched else 'miss'} ({answers})"
            else:
                detail += "; measured miss (no accepted sound)"
        details.append(detail)
    result = [
        f"distinct designs ignoring name: {len(designs)}",
        *details,
        f"cue matches {matches} of {len(details)} scored requests",
    ]
    if "capture readings" in header:
        result.append(f"measured cue matches {measured_matches} of {len(details)} scored requests")
        result.append(f"measured sounds for {measured} of {len(details)} scored requests")
    return result


def verify_report(path, prompts):
    with Path(path).open(encoding="utf-8") as report:
        lines = report.read().splitlines(keepends=True)
    if not lines or tuple(lines[0].rstrip("\n").split("\t")) != RESULT_HEADER:
        raise ValueError("wrong result header")
    prompt_count = len(prompts)
    if len(lines) <= prompt_count + 1 or lines[prompt_count + 1] != "\n":
        raise ValueError("missing result rows or separator")

    rows = []
    for seed, (request, line) in enumerate(zip(prompts, lines[1:prompt_count + 1]), 1):
        row = dict(zip(RESULT_HEADER, line.rstrip("\n").split("\t"), strict=True))
        if row["seed"] != str(seed) or row["request"] != request:
            raise ValueError(f"wrong request at seed {seed}")
        raw_draft = json.loads(row["draft"])
        if not isinstance(raw_draft, str) or row["attempts"] not in {"0", "1", "2"}:
            raise ValueError(f"invalid draft record at seed {seed}")
        if row["decision"] == "accepted":
            if (row["reason"] or row["active design"] != "activated"
                    or row["engine"] != "375 blocks at each speed" or not draft_values(row["draft"])):
                raise ValueError(f"missing acceptance proof at seed {seed}")
            readings(row)
        elif row["decision"] == "refused":
            if (not row["reason"] or row["active design"] != "unchanged"
                    or row["engine"] != "skipped" or row["capture readings"] != "none"):
                raise ValueError(f"missing refusal proof at seed {seed}")
        else:
            raise ValueError(f"unknown decision at seed {seed}")
        rows.append(row)

    scores = score_rows(iter(lines))
    if [line.rstrip("\n") for line in lines[prompt_count + 2:]] != scores:
        raise ValueError("cue scores do not match the rows")
    return rows, scores


def verify_pair(prompt_file, before_file, after_file):
    prompts = Path(prompt_file).read_text(encoding="utf-8").splitlines()
    if len(prompts) != 50 or len(set(prompts)) != 50 or not all(prompts):
        raise ValueError("expected 50 distinct requests")
    before, before_scores = verify_report(before_file, prompts)
    after, after_scores = verify_report(after_file, prompts)
    for seed, (first, final) in enumerate(zip(before, after), 1):
        if first["attempts"] != "1":
            raise ValueError(f"before row used more than one draft at seed {seed}")
        if seed > 45:
            if (final["attempts"] != "0" or final["decision"] != "refused"
                    or not final["reason"].startswith("request ") or json.loads(final["draft"])):
                raise ValueError(f"request should have been refused before generation at seed {seed}")
        elif first["decision"] == "accepted":
            if final != first:
                raise ValueError(f"first acceptance changed at seed {seed}")
        elif final["attempts"] != "2":
            raise ValueError(f"a refused first draft did not get one retry at seed {seed}")

    for label, rows, scores in (("before", before, before_scores), ("after", after, after_scores)):
        totals = Counter(row["decision"] for row in rows)
        retries = [row for row in rows if row["attempts"] == "2"]
        recovered = sum(row["decision"] == "accepted" for row in retries)
        blocked = sum(row["attempts"] == "0" for row in rows)
        print(f"{label}: accepted {totals['accepted']} of 50, refused {totals['refused']} of 50")
        print(f"{label}: retried {len(retries)}, recovered {recovered}, blocked {blocked} requests")
        for score in scores[-3:]:
            print(f"{label}: {score}")
    print("PASS: verified 50 paired requests, capture readings and refusal checks")


class FollowTest(unittest.TestCase):
    def test_cue_directions_use_capture_readings(self):
        bands = {"630": -32, "800": -35, "1000": -36, "4000": -30}
        self.assertEqual(
            measured_directions(220, 1.2, bands),
            {
                "tone1 lower": True,
                "tone2 higher": True,
                "noise louder or wider": True,
                "pitch smaller": True,
                "pitch larger": False,
            },
        )
        self.assertEqual(
            measured_directions(500, 4, {"630": -20, "1000": -20, "4000": -36}),
            {
                "tone1 lower": False,
                "tone2 higher": False,
                "noise louder or wider": False,
                "pitch smaller": False,
                "pitch larger": True,
            },
        )

    def test_scores_made_up_rows_by_full_words_and_ignores_names(self):
        design = (
            "name = Sample\ntone1 = 200 Hz, level -6 dB\n"
            "tone2 = 12000 Hz, level -13 dB\nnoise_band = 500 to 12000 Hz, level -60000 dB\n"
            "pitch_per_kmh = 10.40 %"
        )
        rows = io.StringIO()
        rows.write(
            "seed\trequest\tdecision\treason\tactive design\tengine\tgeneration ms\tdraft\n"
        )
        for seed, request, draft in (
            (1, "Warm and bright with HISS.", design),
            (2, "Deep and calm.", design.replace("Sample", "Other").replace("200 Hz", "200.0 Hz")),
            (3, "Glowing sound.", design),
            (4, "A silver tone.", "incomplete"),
            (46, "A whistle.", design),
        ):
            rows.write(f"{seed}\t{request}\taccepted\t\tactivated\t375 blocks\t1\t{json.dumps(draft)}\n")
        rows.write("\naccepted 5 of 5\n")
        rows.seek(0)

        result = score_rows(rows)
        self.assertIn("distinct designs ignoring name: 1", result)
        self.assertIn("cue seed 1: match (tone1 lower yes, tone2 higher yes, noise louder or wider yes)", result)
        self.assertIn("cue seed 2: miss (tone1 lower yes, pitch smaller no)", result)
        self.assertIn("cue seed 4: miss (incomplete draft)", result)
        self.assertEqual(result[-1], "cue matches 1 of 3 scored requests")


if __name__ == "__main__":
    if sys.argv[1:] == ["--self-test"]:
        unittest.main(argv=[sys.argv[0]])
    elif len(sys.argv) == 5 and sys.argv[1] == "--verify":
        try:
            verify_pair(*sys.argv[2:])
        except (OSError, ValueError) as error:
            sys.exit(f"FAIL: {error}")
    elif len(sys.argv) == 2:
        with Path(sys.argv[1]).open(encoding="utf-8") as rows:
            print(*score_rows(rows), sep="\n")
    else:
        sys.exit("Usage: t8-follow.py REPORT | --self-test | --verify PROMPTS BEFORE AFTER")
