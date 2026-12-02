import unittest

from check_design import completion_text, parses


DESIGN = """name = warm hum
tone1 = 220 Hz, level -6 dB
tone2 = 880 Hz, level -12 dB
noise_band = 1000 to 2500 Hz, level -18 dB
pitch_per_kmh = 1.0 %
"""


class DesignTest(unittest.TestCase):
    def test_accepts_complete_design(self):
        self.assertTrue(parses(DESIGN))
        self.assertTrue(parses(DESIGN.rstrip("\n")))

    def test_rejects_missing_or_extra_text(self):
        for invalid in (DESIGN.splitlines()[0], DESIGN + "Done!\n", "Result:\n" + DESIGN):
            with self.subTest(invalid=invalid):
                self.assertFalse(parses(invalid))

    def test_rejects_wrong_units_or_key_order(self):
        for invalid in (DESIGN.replace("220 Hz", "220 kHz"), DESIGN.replace("tone1", "tone2")):
            with self.subTest(invalid=invalid):
                self.assertFalse(parses(invalid))

    def test_rejects_non_ascii_digits(self):
        self.assertFalse(parses(DESIGN.replace("220", "２２０")))

    def test_extracts_only_the_known_completion_footer(self):
        footer = " [end of text]\n\n\n"
        self.assertEqual(completion_text(DESIGN + footer), DESIGN)
        self.assertEqual(completion_text(DESIGN.rstrip("\n") + footer), DESIGN.rstrip("\n"))
        self.assertIsNone(completion_text(DESIGN + footer + "extra"))
        self.assertFalse(parses(completion_text(DESIGN + "extra\n" + footer)))


if __name__ == "__main__":
    unittest.main()
