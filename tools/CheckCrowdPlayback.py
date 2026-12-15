"""Run the ten NPC cohorts or audit their recorded, paired measurements."""
import argparse
from pathlib import Path
import subprocess
from statistics import mean

import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from CheckPoseSweep import parse

COHORTS = {
    "pose-sweep": 90555, "holdout": 91000, "shifted": 92300, "replicate": 96000,
    "steady": 97100, "repeat": 98200, "articulated": 100300, "moving": 105400,
    "crowd": 111500, "mixed": 113600,
}


def load(path, first):
    data = path.read_bytes()
    text = data.decode("utf-16" if data.startswith((b"\\xff\\xfe", b"\\xfe\\xff")) else "utf-8-sig")
    rows, _ = parse(text)
    if min(key[0] for key in rows) != first:
        raise ValueError(f"{path.name} contains the wrong cohort")
    if any("onsetSum" not in row or "outages" not in row for row in rows.values()):
        raise ValueError(f"{path.name} lacks initial display or availability measurements")
    return rows


def summary(rows):
    def total(k):
        return sum(int(row[k]) for row in rows.values())
    def peak(k):
        return max(int(row[k]) for row in rows.values())
    rigs = total("rigs")
    return dict(observations=total("frames"), gaps=total("missingFrames"),
                longest=peak("longest"), matching=total("matching"), checked=total("checkpoints"),
                absent=total("absent"), worst_m=max(float(r["maxRootM"]) for r in rows.values()),
                offsets=total("checkpoints")-total("rootsWithin0.5m"), outages=total("outages"),
                offline=total("offlineFrames"), saturated=total("saturatedFrames"),
                first_shows=rigs, over_500ms=total("overHalf"),
                selection_ms=round(total("onsetSum")*1000/(rigs*60), 3),
                selection_peak_ms=round(peak("onsetMax")*1000/60, 3),
                send_ms=round(total("afterSum")*1000/(rigs*60), 3),
                send_peak_ms=round(peak("afterMax")*1000/60, 3),
                startup_bytes=total("startupBytes"),
                motion_KiB_s=round(mean(float(r["KiB/s"]) for r in rows.values()), 3))


def compare(before, current):
    if current.keys() != before.keys():
        raise ValueError("Different simulation sets")
    for key, row in current.items():
        old = before[key]
        for field in ("missingFrames", "absent", "outages", "offlineFrames", "saturatedFrames"):
            if int(row[field]) > int(old[field]):
                raise ValueError(f"{key} increased {field}")
        if int(row["matching"]) < int(old["matching"]):
            raise ValueError(f"{key} fewer matching poses")
        if int(row["outages"]) or int(row["rootsWithin0.5m"]) != int(row["checkpoints"]):
            raise ValueError(f"{key} lost player or position outside tolerance")
    prev, now = summary(before), summary(current)
    for field in ("over_500ms", "selection_ms", "send_ms", "selection_peak_ms", "send_peak_ms", "longest"):
        if now[field] > prev[field]:
            raise ValueError(f"Regression in {field}")
    return prev, now


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", type=Path, help="directory with the current logs")
    parser.add_argument("--run", type=Path, help="generate new logs with coop_posecheck, in a new directory")
    parser.add_argument("--baseline", type=Path, help="directory of reference logs without -before suffix")
    args = parser.parse_args()
    if args.run:
        if not args.baseline:
            parser.error("--run requires --baseline")
        args.logs.mkdir(parents=True, exist_ok=False)
    current, before = {}, {}
    for stem, first in COHORTS.items():
        log = args.logs / f"{stem}.log"
        ref = args.baseline / log.name if args.baseline else args.logs / f"{stem}-before.log"
        before.update(load(ref, first))
        if args.run:
            mode = "sweep" if stem == "pose-sweep" else stem
            with log.open("xb") as out:
                subprocess.run([args.run.resolve(), "--"+mode], stdout=out, check=True)
        current.update(load(log, first))
    old, now = compare(before, current)
    for label, totals in (("baseline", old), ("candidate", now)):
        print(label, *(f"{k}={v}" for k, v in totals.items()))
    print("PASS", len(current), "paired scenarios, simulation only")


if __name__ == "__main__":
    main()
