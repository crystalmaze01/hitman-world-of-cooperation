"""Accounting for every checkpoint in the headless NPC fixture."""
import unittest

from CheckPoseSweep import parse


class TestPoseSweep(unittest.TestCase):
    def setUp(self):
        self.rows = [
            f"seed={i} loss={loss}% actors=300 rigs=32 bones=231 checkpoints=320 "
            "matching=320 absent=0 rootsWithin0.5m=320 frames=19200 missingFrames=0 "
            "longest=0 maxRootM=0.412 KiB/s=75.34 msPerPairTick=0.201"
            for i in range(91000, 91020) for loss in (0, 5, 15)
        ]

    def test_comparison_rejects_one_worse_run_or_unmeasured_startup(self):
        from CheckCrowdPlayback import compare
        rows = [r+" onsetSum=320 onsetMax=40 afterSum=180 afterMax=21 overHalf=1 startupBytes=500"
                " outages=0 offlineFrames=0 maxReleased=0 ownerChanges=0 saturatedFrames=0" for r in self.rows]
        old, _ = parse("\n".join(rows))
        self.assertEqual(compare(old, old)[1]["first_shows"], 1920)
        for bad in (rows[0].replace("onsetMax=40", "onsetMax=50"),
                    rows[0].replace("missingFrames=0 longest=0", "missingFrames=1 longest=1"),
                    rows[0].replace("afterSum=180", "afterSum=200")):
            new, _ = parse("\n".join([bad]+rows[1:]))
            with self.assertRaises(ValueError):
                compare(old, new)

    def test_onset_requires_every_run_and_valid_times(self):
        rows = [r+" onsetSum=320 onsetMax=40 afterSum=180 afterMax=21 overHalf=1 startupBytes=500" for r in self.rows]
        parse("\n".join(rows))
        for bad in (self.rows[0],rows[0].replace("afterMax=21","afterMax=42"),
                    rows[0].replace("overHalf=1","overHalf=0"),rows[0].replace("startupBytes=500","")):
            with self.assertRaises(ValueError):
                parse("\n".join([bad]+rows[1:]))

    def test_independent_dense_and_mixed_rigs(self):
        for seed,tag in (("1115"," multiAxis=152 moving=184"),("1136"," denseRigs=16 moving=59 planar=1")):
            rows = [r.replace("seed=910","seed="+seed) for r in self.rows]
            parse("\n".join(r+tag for r in rows))
            with self.assertRaises(ValueError):
                parse("\n".join(rows))

    def test_turning_rigs_require_motion_counters(self):
        rows = [line.replace("seed=910", "seed=1054") for line in self.rows]
        with self.assertRaises(ValueError):
            parse("\n".join(rows))
        tagged = [line + " multiAxis=27 moving=59 planar=1" for line in rows]
        parse("\n".join(tagged))
        tagged[3] = tagged[3].replace("moving=59", "moving=58")
        with self.assertRaises(ValueError):
            parse("\n".join(tagged))

    def test_counters_cannot_disappear_or_underreport_a_release(self):
        counter = " outages=1 offlineFrames=3 maxReleased=300 ownerChanges=0 saturatedFrames=45"
        full = [line + counter for line in self.rows]
        parse("\n".join(full))
        for bad in (self.rows[0], full[0].replace("Frames=3 ", "Frames=0 "), full[0].replace("Released=300", "Released=301")):
            with self.assertRaises(ValueError):
                parse("\n".join([bad] + full[1:]))

    def test_require_complete_comparable_runs(self):
        self.assertEqual(len(parse("\n".join(self.rows))[0]), 60)
        for data in (self.rows[:-1], self.rows + self.rows[:1]):
            with self.assertRaises(ValueError):
                parse("\n".join(data))

    def test_require_diagnostic_for_each_positional_error(self):
        self.rows[0] = self.rows[0].replace("0.5m=320", "0.5m=319").replace("0.412", "0.512")
        drift = "drift seed=91000 loss=0 cycle=1 id=4096 error=0.512"
        parse("\n".join([drift] + self.rows))
        for records in ([], [drift, drift], [drift.replace("0.512", "0.522")], [drift.replace("4096", "8000")]):
            with self.assertRaises(ValueError):
                parse("\n".join(records + self.rows))

    def test_absence_and_mismatch_separate_from_root(self):
        self.rows[0] = self.rows[0].replace("matching=320 absent=0", "matching=318 absent=1").replace(
            "missingFrames=0 longest=0", "missingFrames=12 longest=8")
        miss = "miss seed=91000 loss=0 cycle=1 id=4096 absent=1"
        stale = "miss seed=91000 loss=0 cycle=1 id=4097 absent=0"
        parse("\n".join([miss, stale] + self.rows))
        for rows in ([miss], [miss, miss], [miss, stale.replace("absent=0", "absent=1")]):
            with self.assertRaises(ValueError):
                parse("\n".join(rows + self.rows))


if __name__ == "__main__":
    unittest.main()
