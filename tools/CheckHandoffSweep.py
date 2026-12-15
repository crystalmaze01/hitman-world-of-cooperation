"""Check staged handoffs against the generated actions and compare matched seed sets."""
from collections import Counter
import math
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from CheckScriptCoverage import read_table


def validate(rows, actions, *, baseline=False):
    expected = {(action, run, loss) for action in actions for run in range(8) for loss in (0, 15)}
    for row in rows:
        key = (row["entry"], int(row["run"]), int(row["loss_pct"]))
        if key not in expected or actions[key[0]] != (row["mode"], row["actor"]):
            raise ValueError(f"Unknown, mismatched or duplicate case {key}")
        expected.remove(key)
        host, owner, motion, action, phase, total = (
            float(row[col + "_ms"]) for col in ("host", "owner", "motion", "action", "phase", "transfer")
        )
        if not (0 < host <= owner <= min(motion, action) and 0 <= phase <= total and
                max(motion, action, phase) == total and math.isfinite(total)):
            raise ValueError(f"Inconsistent authority times {key}")
        if not baseline or "attempts" in row:
            if not (0 <= float(row["submit_ms"]) <= float(row["deliver_ms"]) <= host and
                    int(row["attempts"]) >= 1 and int(row["held_ticks"]) >= 0):
                raise ValueError(f"Invalid decision delivery {key}")
        if int(row["bytes"]) <= 0 or int(row["drops"]) < 0:
            raise ValueError(f"Invalid traffic counts {key}")
        if row["result"] != "pass" and not (baseline and row["result"] == "terminal"):
            raise ValueError(f"Failed {key} at {row['result']}")
    if expected:
        raise ValueError(f"Missing {len(expected)} cases")


def summary(rows, name):
    for loss in ("0", "15"):
        group = [r for r in rows if r["loss_pct"] == loss]
        print(name, "loss_pct", loss, "cases", len(group), dict(Counter(r["result"] for r in group)))
        if "attempts" in group[0]:
            print("attempts", dict(sorted(Counter(int(r["attempts"]) for r in group).items())),
                  "held_ticks", sum(int(r["held_ticks"]) for r in group),
                  "copies", sum(int(r.get("copies", 0)) for r in group))
        print("stage mean p50 p95 p99 max")
        for stage in ("host_ms", "owner_ms", "motion_ms", "action_ms", "transfer_ms", "wait_motion_ms", "bytes"):
            samples = sorted(float(r["motion_ms"]) - float(r["owner_ms"]) if stage == "wait_motion_ms"
                             else float(r[stage]) for r in group)
            n = len(samples)
            values = [sum(samples)/n, samples[n//2], samples[n*95//100], samples[n*99//100], samples[-1]]
            print(stage, *(f"{value:.1f}" for value in values))


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        sys.exit("CheckHandoffSweep.py authored-plays.tsv sweep.tsv [sweep-before.tsv]")
    actions = {r["entry"]: (r["mode"], r["actor"]) for r in read_table(Path(sys.argv[1]))}
    if not actions:
        sys.exit("Missing validated action list")
    for pos in reversed(range(2, len(sys.argv))):
        rows = read_table(Path(sys.argv[pos]))
        validate(rows, actions, baseline=pos == 3)
        summary(rows, Path(sys.argv[pos]).name)
