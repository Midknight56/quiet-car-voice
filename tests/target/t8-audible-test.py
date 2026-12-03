import subprocess
import sys
import tempfile
import unittest
import wave
from pathlib import Path


RATE = 48_000
CHECK = Path(__file__).with_name("t8-audible.py")
SILENCE = b"\0" * 4
LEFT = b"\0\x20\0\0"
RIGHT = b"\0\0\0\x20"


class AudibleTest(unittest.TestCase):
    def run_check(self, frames):
        with tempfile.TemporaryDirectory() as folder:
            recording = Path(folder) / "mix.wav"
            with wave.open(str(recording), "wb") as wav:
                wav.setparams((2, 2, RATE, 0, "NONE", "not compressed"))
                wav.writeframes(frames)
            return subprocess.run(
                [sys.executable, str(CHECK), str(recording), "2"],
                text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            )

    def expect(self, frames, status, detail):
        result = self.run_check(frames)
        self.assertIn(detail, result.stdout)
        self.assertEqual(status, result.returncode, result.stdout)

    def test_injected_twelve_ms_gap(self):
        # The gap crosses a read boundary at one second.
        self.expect(LEFT * (RATE - 288) + SILENCE * 576 + RIGHT * (RATE - 288),
                    1, "gaps=1 longest_silent_frames=576")

    def test_two_blocks_are_allowed(self):
        self.expect(SILENCE * RATE + LEFT * RATE + SILENCE * 512 + RIGHT * (RATE - 512),
                    0, "gaps=0 longest_silent_frames=512")

    def test_separate_and_trailing_gaps(self):
        self.expect(LEFT * (RATE - 513) + SILENCE * 513 + RIGHT * (RATE - 600) + SILENCE * 600,
                    1, "gaps=2 longest_silent_frames=600")

    def test_truncated_recording(self):
        self.expect(LEFT * (2 * RATE - 1), 1, "recording ended before the warning window")

    def test_all_silent_recording(self):
        self.expect(SILENCE * (2 * RATE), 1, "no warning sound in the recording")


if __name__ == "__main__":
    unittest.main()
