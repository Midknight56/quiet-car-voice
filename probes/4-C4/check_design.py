import re
import sys
from pathlib import Path


NUMBER = r"[0-9]{1,5}(?:\.[0-9]{1,2})?"
LEVEL = rf"-?{NUMBER}"
DESIGN = re.compile(
    r"name = [A-Za-z]+(?: [A-Za-z]+){0,4}\n"
    rf"tone1 = {NUMBER} Hz, level {LEVEL} dB\n"
    rf"tone2 = {NUMBER} Hz, level {LEVEL} dB\n"
    rf"noise_band = {NUMBER} to {NUMBER} Hz, level {LEVEL} dB\n"
    rf"pitch_per_kmh = {NUMBER} %\n?"
)


def parses(text):
    return DESIGN.fullmatch(text) is not None


def completion_text(text):
    footer = " [end of text]\n\n\n"
    if text.endswith(footer):
        return text.removesuffix(footer)
    return None


if __name__ == "__main__":
    path = Path(sys.argv[1])
    text = path.read_text(encoding="utf-8")
    if len(sys.argv) == 3:
        text = completion_text(text)
        path = Path(sys.argv[2])
        path.write_text(text or "", encoding="utf-8")
    valid = text is not None and parses(text)
    print(f"{path.name} parses={'yes' if valid else 'no'}")
    sys.exit(0 if valid else 1)
