"""Exercise the film word check with actual video frames."""

from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


CHECKER = Path(__file__).with_name("check.py")


class FilmWordsTest(unittest.TestCase):
    def screen(self, folder, second_screen):
        path = Path(folder) / "sample.mp4"
        draw = (
            "drawtext=text='Quiet Car Voice':fontsize=70:fontcolor=white:"
            "x=(w-tw)/2:y=(h-th)/2:enable='lt(t,2)',"
            f"drawtext=text='{second_screen}':fontsize=70:fontcolor=white:"
            "x=(w-tw)/2:y=(h-th)/2:enable='gte(t,2)'"
        )
        subprocess.run(
            ["ffmpeg", "-nostdin", "-v", "error", "-threads", "1", "-y",
             "-f", "lavfi", "-i", "color=black:s=960x540:r=24:d=4",
             "-vf", draw, "-c:v", "libx264", "-threads", "1", str(path)],
            check=True,
        )
        return subprocess.run(
            [sys.executable, str(CHECKER), str(path), "--words-only"],
            capture_output=True, text=True,
        )

    def test_banned_word_in_second_sample_fails(self):
        with tempfile.TemporaryDirectory() as folder:
            result = self.screen(folder, "Sound from sandbox")
        output = result.stdout + result.stderr
        self.assertNotEqual(result.returncode, 0, output)
        self.assertIn("FAIL Blocked word at 2 s", output)

    def test_clean_frames_pass(self):
        with tempfile.TemporaryDirectory() as folder:
            result = self.screen(folder, "Guard takes over")
        output = result.stdout + result.stderr
        self.assertEqual(result.returncode, 0, output)
        self.assertIn("PASS 2 frames at 2 s intervals", output)


if __name__ == "__main__":
    unittest.main()
