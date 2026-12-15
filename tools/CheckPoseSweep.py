"""Validate pose fixture logs including gaps between one-second checkpoints."""
from collections import Counter
import math
from pathlib import Path
import sys


def parse(data):
    runs = {}
    misses = {}
    drift = {}
    for line in data.splitlines():
        if not line.strip():
            continue
        row = dict(part.split("=", 1) for part in line.split() if "=" in part)
        key = (int(row["seed"]), int(row["loss"].rstrip("%")))
        if line.startswith(("miss ", "drift ")):
            index = (int(row["cycle"]), int(row["id"]))
            if not (0 <= index[0] < 10 and 4096 <= index[1] < 4128):
                raise ValueError(f"Unknown checkpoint {key} {index}")
            if line.startswith("drift "):
                if not math.isfinite(float(row["error"])) or float(row["error"]) < .5:
                    raise ValueError(f"Invalid drift {key} {index}")
                fail = drift.setdefault(key, {})
            else:
                if row["absent"] not in ("0", "1"):
                    raise ValueError(f"Invalid pose absence {key} {index}")
                fail = misses.setdefault(key, {})
            if index in fail:
                raise ValueError(f"Duplicate checkpoint {key} {index}")
            fail[index] = row
            continue
        if key in runs:
            raise ValueError(f"Duplicate run {key}")
        for field, value in (("actors", 300), ("rigs", 32), ("bones", 231), ("checkpoints", 320), ("frames", 19200)):
            if int(row[field]) != value:
                raise ValueError(f"Unexpected {field} {key}")
        for field in ("KiB/s", "msPerPairTick", "maxRootM"):
            if not math.isfinite(float(row[field])) or float(row[field]) < 0:
                raise ValueError(f"Invalid {field} {key}")
        if not 0 <= int(row["longest"]) <= min(600, int(row["missingFrames"])) <= 600 or not (
                int(row["absent"]) <= int(row["missingFrames"]) <= 19200):
            raise ValueError(f"Invalid frame accounting {key}")
        extra = {"outages", "offlineFrames", "maxReleased", "ownerChanges", "saturatedFrames"}
        if extra.intersection(row):
            if (not extra.issubset(row) or
                    not 0 <= int(row["outages"]) <= int(row["offlineFrames"]) <= 600 or
                    bool(int(row["outages"])) != bool(int(row["offlineFrames"])) or
                    not 0 <= int(row["maxReleased"]) <= 300 or int(row["ownerChanges"]) < 0 or
                    not 0 <= int(row["saturatedFrames"]) <= 600):
                raise ValueError(f"Invalid stream counters {key}")
        onset = {"onsetSum", "onsetMax", "afterSum", "afterMax", "overHalf", "startupBytes"}
        if onset.intersection(row):
            if not onset.issubset(row):
                raise ValueError(f"Incomplete startup counters {key}")
            total, peak, after, tail, late, size = (int(row[k]) for k in (
                "onsetSum", "onsetMax", "afterSum", "afterMax", "overHalf", "startupBytes"))
            if not (0 <= tail <= peak <= total <= 32*peak and tail <= after <= min(total,32*tail)
                    and 0 <= late <= 32 and 31*late <= total and bool(late)==(peak>30) and size>0):
                raise ValueError(f"Invalid startup counters {key}")
        runs[key] = row
    if len({"onsetSum" in row for row in runs.values()}) > 1:
        raise ValueError("Missing startup counters")
    if len({"outages" in row for row in runs.values()}) > 1:
        raise ValueError("Missing stream counters")
    first = min((k[0] for k in runs), default=0)
    if first not in (90555, 91000, 92300, 96000, 97100, 98200, 100300, 105400, 111500, 113600) or set(runs) != {
            (seed, loss) for seed in range(first, first+20) for loss in (0, 5, 15)} or (misses.keys() | drift.keys()) - runs.keys():
        raise ValueError("Incomplete pose sweep")
    for key, row in runs.items():
        if first in (100300, 111500) and (row.get("multiAxis"), row.get("moving")) != ("152", "184"):
            raise ValueError(f"Incomplete articulated pose {key}")
        if first == 105400 and (row.get("multiAxis"), row.get("moving"), row.get("planar")) != ("27", "59", "1"):
            raise ValueError(f"Incomplete moving pose {key}")
        if first == 113600 and (row.get("denseRigs"), row.get("moving"), row.get("planar")) != ("16", "59", "1"):
            raise ValueError(f"Incomplete mixed pose {key}")
        offsets = drift.get(key, {})
        peak = float(row["maxRootM"])
        if (int(row["rootsWithin0.5m"]) + len(offsets) != 320 or
                (not offsets and peak > .5) or
                (offsets and peak != max(float(entry["error"]) for entry in offsets.values()))):
            raise ValueError(f"Inconsistent root positions {key}")
        gaps = misses.get(key, {})
        if int(row["matching"]) + len(gaps) != 320 or int(row["absent"]) != sum(
                int(entry["absent"]) for entry in gaps.values()):
            raise ValueError(f"Inconsistent checkpoints {key}")
    return runs, misses


def report(path):
    data = path.read_bytes()
    runs, misses = parse(data.decode("utf-16" if data.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"))
    print(path.name)
    print("loss checked matching absent frames missing longest mismatched_basis pending_request mean_KiB_per_sec rootsWithin0.5m maxRootM")
    output = {}
    for loss in (0, 5, 15):
        group = [row for key, row in runs.items() if key[1] == loss]
        absent = [r for key, rows in misses.items() if key[1] == loss for r in rows.values() if r["absent"] == "1"]
        totals = Counter({k: sum(int(row[k]) for row in group)
                          for k in ("checkpoints", "matching", "absent", "frames", "missingFrames", "rootsWithin0.5m")})
        output[loss] = totals
        print(loss, totals["checkpoints"], totals["matching"], totals["absent"], totals["frames"],
              totals["missingFrames"], max(int(row["longest"]) for row in group),
              sum(r.get("basisMatch") == "0" for r in absent), sum(r.get("request") == "1" for r in absent),
              round(sum(float(r["KiB/s"]) for r in group) / len(group), 2), totals["rootsWithin0.5m"],
              max(float(row["maxRootM"]) for row in group))
    if "outages" in next(iter(runs.values())):
        for loss in (0, 5, 15):
            group = [row for key, row in runs.items() if key[1] == loss]
            output[loss]["outages"] = sum(int(r["outages"]) for r in group)
            print("streams", loss, "outages", output[loss]["outages"],
                  "offline_frames", sum(int(r["offlineFrames"]) for r in group),
                  "saturated_frames", sum(int(r["saturatedFrames"]) for r in group))
    if "onsetSum" in next(iter(runs.values())):
        samples = len(runs)*32
        def total(k): return sum(int(r[k]) for r in runs.values())
        def maximum(k): return max(int(r[k]) for r in runs.values())
        print("onset",samples,"mean_ticks",round(total("onsetSum")/samples,3),"max_ticks",maximum("onsetMax"),
              "after_send_mean_ticks",round(total("afterSum")/samples,3),"after_send_max_ticks",maximum("afterMax"),
              "over_500ms",total("overHalf"),"startup_bytes",total("startupBytes"))
    return output, set(runs)


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        sys.exit("CheckPoseSweep.py pose-sweep.log [pose-sweep-before.log]")
    current, keys = report(Path(sys.argv[1]))
    if len(sys.argv) == 3:
        baseline, previous_keys = report(Path(sys.argv[2]))
        if keys != previous_keys:
            sys.exit("Cannot compare different seed sets")
        for loss in current:
            if current[loss]["missingFrames"] > baseline[loss]["missingFrames"] or (
                    current[loss]["matching"] < baseline[loss]["matching"]):
                sys.exit(f"Aggregate regression at {loss}% loss")
    for loss, rows in current.items():
        if rows.get("outages"):
            sys.exit(f"False peer retirement at {loss}% loss")
        if rows["rootsWithin0.5m"] != rows["checkpoints"]:
            sys.exit(f"Position regression at {loss}% loss")
