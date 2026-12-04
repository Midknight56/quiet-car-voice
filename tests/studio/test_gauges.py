"""Check that each gauge needle points where its reading says.

The studio page draws a speed gauge (0 to 60 km/h) and a pitch gauge (200 to 600 Hz).
The scale starts at 135 degrees and sweeps 270 degrees clockwise, so the needle for a value
is at 135 + 270 * (value - min) / (max - min) degrees. These tests run the real page in a
headless browser with made up status values, then read the needle angle and the end of the
amber fill arc from the page. They also check that the needle has no sweep animation: a
screenshot taken a moment after a reading changes must show the needle already at the new
value, not part of the way there.

Run from the repository root in the Linux shell:
    python3 -B -m unittest discover -s tests/studio -v
Set T7_BROWSER to use another headless browser binary.
"""

import http.server
import json
import math
import os
from pathlib import Path
import re
import subprocess
import tempfile
import threading
import unittest

ROOT = Path(__file__).resolve().parents[2]
STUDIO = ROOT / "src" / "studio"
BROWSER = Path(os.environ.get(
    "T7_BROWSER",
    Path.home() / ".cache/qnx-browser/chrome-headless-shell-linux64/chrome-headless-shell",
))
SPEED_RANGE = (0, 60)
PITCH_RANGE = (200, 600)
CENTRE = 120


def expected_angle(low, high, value):
    return 135 + 270 * (value - low) / (high - low)


def status(speed, pitch):
    bands = [[round(20 * 10 ** (3 * i / 30)), -60.0] for i in range(31)]
    return {"market": "US FMVSS 141", "rules": [["Pitch rise", "Passed"]], "vehicleAvailable": True,
            "speed": speed, "gear": 1, "pedal": 0, "ready": 1, "old": False, "delayId": 0,
            "delay": "idle", "delayMs": None, "guard": False, "source": "Design preview",
            "pitch": pitch, "rms": -20.0, "bands": bands}


class Studio:
    """Serve the page files with fixed status values on a free local port."""

    def __init__(self, speed, pitch):
        reading = json.dumps(status(speed, pitch)).encode()
        design = (STUDIO / "city.design").read_bytes()
        files = {"/": ("index.html", "text/html"), "/studio.css": ("studio.css", "text/css"),
                 "/studio.js": ("studio.js", "text/javascript")}

        class Handler(http.server.BaseHTTPRequestHandler):
            def do_GET(self):
                if self.path in files:
                    name, kind = files[self.path]
                    body = (STUDIO / name).read_bytes()
                elif self.path == "/status":
                    body, kind = reading, "application/json"
                elif self.path == "/approved":
                    body, kind = design, "text/plain"
                else:
                    self.send_response(404)
                    self.end_headers()
                    return
                self.send_response(200)
                self.send_header("Content-Type", kind)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *args):
                pass

        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.url = f"http://127.0.0.1:{self.server.server_address[1]}/"
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def close(self):
        self.server.shutdown()
        self.server.server_close()

    def dom(self):
        with tempfile.TemporaryDirectory() as profile:
            result = subprocess.run(
                [str(BROWSER), "--headless", "--disable-gpu", "--no-sandbox", "--mute-audio",
                 f"--user-data-dir={profile}", "--virtual-time-budget=4000", "--dump-dom", self.url],
                check=True, capture_output=True, text=True, timeout=60)
        return result.stdout


def needle(dom, gauge):
    """Return the needle angle and the angle of the end of the fill arc, in degrees."""
    block = re.search(rf'<svg id="{gauge}".*?</svg>', dom, re.S)[0]
    rotor = re.search(r'<g class="rotor" style="transform: rotate\(([-\d.]+)deg\);?">', block)
    fill = re.search(r'<path class="fill" d="([^"]*)"', block)
    turned = float(rotor[1]) % 360
    if not fill[1]:
        return turned, None
    end = re.search(r"A[\d.]+ [\d.]+ 0 [01] 1 ([-\d.]+) ([-\d.]+)$", fill[1])
    x, y = float(end[1]) - CENTRE, float(end[2]) - CENTRE
    return turned, math.degrees(math.atan2(y, x)) % 360


class Gauges(unittest.TestCase):
    def read(self, speed, pitch, gauge):
        studio = Studio(speed, pitch)
        try:
            return needle(studio.dom(), gauge)
        finally:
            studio.close()

    def assert_needle(self, gauge, scale, value, speed, pitch):
        turned, fill_end = self.read(speed, pitch, gauge)
        want = expected_angle(*scale, value) % 360
        self.assertAlmostEqual(turned, want, places=1, msg=f"{gauge} needle at {value}")
        self.assertIsNotNone(fill_end, f"{gauge} at {value} has a fill arc")
        self.assertAlmostEqual(fill_end, want, places=1, msg=f"{gauge} fill arc end at {value}")

    def test_pitch_needle_for_200_440_and_600_hz(self):
        self.assert_needle("pitch-gauge", PITCH_RANGE, 440, 5, 440.0)
        self.assert_needle("pitch-gauge", PITCH_RANGE, 600, 20, 600.0)
        turned, fill_end = self.read(5, 200.0, "pitch-gauge")
        self.assertAlmostEqual(turned, 135.0, places=1)
        self.assertIsNone(fill_end, "no fill arc at the start of the scale")

    def test_440_hz_is_just_right_of_the_top_mark(self):
        turned, _ = self.read(5, 440.0, "pitch-gauge")
        top = expected_angle(*PITCH_RANGE, 400)
        self.assertAlmostEqual(top, 270.0)
        self.assertTrue(top < turned < top + 90, f"440 Hz needle at {turned}, top mark at {top}")

    def test_speed_needle_for_0_5_and_60_kmh(self):
        self.assert_needle("speed-gauge", SPEED_RANGE, 5, 5, 440.0)
        self.assert_needle("speed-gauge", SPEED_RANGE, 60, 60, 440.0)
        turned, fill_end = self.read(0, 440.0, "speed-gauge")
        self.assertAlmostEqual(turned, 135.0, places=1)
        self.assertIsNone(fill_end, "no fill arc at 0 km/h")

    def test_the_arc_ends_are_at_the_scale_start_and_end(self):
        studio = Studio(5, 440.0)
        try:
            block = re.search(r'<svg id="pitch-gauge".*?</svg>', studio.dom(), re.S)[0]
        finally:
            studio.close()
        track = re.search(r'<path class="track" d="M([-\d.]+) ([-\d.]+) A[\d.]+ [\d.]+ 0 1 1 ([-\d.]+) ([-\d.]+)"', block)
        start = math.degrees(math.atan2(float(track[2]) - CENTRE, float(track[1]) - CENTRE)) % 360
        end = math.degrees(math.atan2(float(track[4]) - CENTRE, float(track[3]) - CENTRE)) % 360
        self.assertAlmostEqual(start, 135.0, places=1)
        self.assertAlmostEqual(end, 45.0, places=1)

    def test_needle_has_no_sweep_animation(self):
        # A needle that animates is caught part of the way by a screenshot while the reading
        # beside it is already final: 440.0 Hz with the needle near 320 Hz.
        css = (STUDIO / "studio.css").read_text(encoding="utf-8")
        rule = re.search(r"\.gauge \.rotor \{([^}]*)\}", css)[1]
        self.assertNotIn("transition", rule)
        self.assertNotIn("animation", rule)


class HeaderSpacing(unittest.TestCase):
    def test_connection_label_and_export_button_have_a_gap(self):
        css = (STUDIO / "studio.css").read_text(encoding="utf-8")
        rule = re.search(r"\.health \{([^}]*)\}", css)[1]
        gap = re.search(r"gap:\s*(\d+)px", rule)
        self.assertIsNotNone(gap, "the health row sets a gap")
        self.assertGreaterEqual(int(gap[1]), 12)


if __name__ == "__main__":
    unittest.main()
