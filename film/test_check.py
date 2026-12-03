"""Exercise the film word check with actual video frames."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import check
from check import check_captions, check_opening


CHECKER = Path(__file__).with_name("check.py")


class FilmOpeningTest(unittest.TestCase):
    @unittest.skipUnless(os.environ.get("QCV_TEST_FILM"), "Set QCV_TEST_FILM to a finished film")
    def test_opening_shows_the_studio(self):
        check_opening(Path(os.environ["QCV_TEST_FILM"]))

    @unittest.skipUnless(os.environ.get("QCV_TEST_FILM"), "Set QCV_TEST_FILM to a finished film")
    def test_opening_has_engine_sound(self):
        check.check_opening_sound(Path(os.environ["QCV_TEST_FILM"]))

    @unittest.skipUnless(os.environ.get("QCV_TEST_FILM"), "Set QCV_TEST_FILM to a finished film")
    def test_opening_has_waveform_motion(self):
        check.check_waveform_motion(Path(os.environ["QCV_TEST_FILM"]))

    @unittest.skipUnless(os.environ.get("QCV_TEST_FILM"), "Set QCV_TEST_FILM to a finished film")
    def test_export_has_no_error_status(self):
        check.check_status(Path(os.environ["QCV_TEST_FILM"]))

    def test_status_visible_for_one_frame_fails(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "sample.mp4"
            check.media("ffmpeg", "-v", "error", "-f", "lavfi", "-i",
                        "color=black:s=960x540:r=24:d=1", "-vf",
                        "drawtext=text='Matching file capture unavailable':fontsize=40:"
                        "fontcolor=white:x=30:y=100:enable='eq(n,13)'",
                        "-c:v", "libx264", "-threads", 1, path)
            with self.assertRaisesRegex(ValueError, "FAIL Error or unavailable status"):
                check.check_status(path)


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

    def test_model_command_in_second_sample_fails(self):
        with tempfile.TemporaryDirectory() as folder:
            result = self.screen(folder, "llama-completion")
        output = result.stdout + result.stderr
        self.assertNotEqual(result.returncode, 0, output)
        self.assertIn("FAIL Blocked word at 2 s", output)

    def test_clean_frames_pass(self):
        with tempfile.TemporaryDirectory() as folder:
            result = self.screen(folder, "Guard takes over")
        output = result.stdout + result.stderr
        self.assertEqual(result.returncode, 0, output)
        self.assertIn("PASS 2 frames at 2 s intervals", output)

    def test_final_caption_can_end_at_rounded_video_duration(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "captions.srt"
            path.write_text("1\n00:00:00,000 --> 00:01:09,667\nQuiet Car Voice\n", encoding="utf-8")
            check_captions(path, 69.666667)
            path.write_text("1\n00:00:00,000 --> 00:01:09,668\nQuiet Car Voice\n", encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "Invalid interval"):
                check_captions(path, 69.666667)


if __name__ == "__main__":
    unittest.main()
