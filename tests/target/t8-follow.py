import io
import json
import re
import sys
import unittest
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


def score_rows(rows):
    header = next(rows).rstrip("\n").split("\t")
    designs = set()
    details = []
    matches = 0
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
        if not values:
            details.append(f"cue seed {seed}: miss (incomplete draft)")
            continue
        checks = directions(values)
        matched = all(checks[cue] for cue in cues)
        matches += matched
        answers = ", ".join(f"{cue} {'yes' if checks[cue] else 'no'}" for cue in cues)
        details.append(f"cue seed {seed}: {'match' if matched else 'miss'} ({answers})")
    return [
        f"distinct designs ignoring name: {len(designs)}",
        *details,
        f"cue matches {matches} of {len(details)} scored requests",
    ]


class FollowTest(unittest.TestCase):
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
    elif len(sys.argv) == 2:
        with Path(sys.argv[1]).open(encoding="utf-8") as rows:
            print(*score_rows(rows), sep="\n")
    else:
        sys.exit("Usage: t8-follow.py REPORT | --self-test")
