from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from FrameReport import parse


class FrameTests(unittest.TestCase):
    def setUp(self):
        self.prefix = "2001-01-01 01:02:03.123 +42.00 INFO "
        self.perf = self.prefix + ("perf | 5 fps (frames 201.0 ms on average, the slowest 272 ms), "
                                  "the mod 1.21 ms a frame (the slowest 8.0 ms), slow-PC mode | in a mission: yes, 0 puppets")
        self.budget = self.prefix + "budget | mode=echo updatePeak=6.01ms maxGap=2.40s ge100ms=17 inactive=0"

    def test_legacy(self):
        rows = list(parse([self.perf, self.perf]))
        self.assertEqual(len(rows), 2)
        self.assertEqual(rows[1]["frameMs"], "201.0")
        self.assertNotIn("mode", rows[0])

    def test_combined(self):
        rows = list(parse([self.perf, self.budget]))
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]["ge100ms"], "17")
        self.assertEqual(rows[0]["updatePeak"], "6.01")
        self.assertEqual(rows[0]["maxGap"], "2.40")

    def test_gap_only(self):
        rows = list(parse([self.perf, self.budget.replace("+42.00", "+62.00")]))
        self.assertEqual(len(rows), 2)
        self.assertNotIn("fps", rows[1])

    def test_ignore_untrusted_strings(self):
        rows = list(parse([self.prefix + "chat | message", self.budget +
                           " user=private mode=private frames=private ge100ms==private"]))
        self.assertNotIn("private", str(rows))
        self.assertEqual(rows[0]["mode"], "echo")
