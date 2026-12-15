"""Read existing local Fix 85/86 logs offline and emit only allowlisted telemetry."""
import argparse
import csv
from pathlib import Path
import re
import sys

HEADER = re.compile(r"^\d{4}-\d\d-\d\d (\d\d:\d\d:\d\d)\.\d+\s+\+([\d.]+)\s+INFO\s+(perf|budget)\s+\|\s+(.*)$")
PERF = re.compile(r"(\d+) fps \(frames ([\d.]+) ms on average, the slowest ([\d.]+) ms\), "
                  r"the mod ([\d.]+) ms a frame \(the slowest ([\d.]+) ms\).*?in a mission: (yes|no),")
BASE = ["time", "fps", "frameMs", "maxFrameMs", "updateMs", "maxUpdateMs", "mission"]
EXTRA = ["mode", "updatePeak", "echoPeak", "uiCpuPeak", "lockPeak", "gapsOver2s", "maxGap",
         "residentMiB", "availableMiB", "frames", "ge50ms", "ge100ms", "updatesGe50ms",
         "inactive", "faultsDelta"]


def parse(lines):
    last, row = None, None
    for line in lines:
        match = HEADER.match(line)
        if not match:
            continue
        time, clock, tag, body = match.groups()
        if tag == "perf":
            if row is not None:
                yield row
            profile = PERF.match(body)
            row = dict(zip(BASE, (time, *profile.groups()))) if profile else None
            last = float(clock)
            continue
        if row is None or not 0 <= float(clock) - last <= 0.5:
            if row is not None:
                yield row
            row = {"time": time}
        for token in body.split():
            key, _, value = token.partition("=")
            if key == "mode" and value in ("solo", "network", "echo"):
                row[key] = value
            elif key in EXTRA[1:]:
                number = re.fullmatch(r"(-?\d+(?:\.\d+)?)(?:ms|s)?", value)
                if number:
                    row[key] = number[1]
        yield row
        last, row = None, None
    if row is not None:
        yield row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    output = csv.DictWriter(sys.stdout, fieldnames=BASE + EXTRA, lineterminator="\n")
    output.writeheader()
    count = 0
    with args.log.open(encoding="utf-8-sig", errors="replace") as log:
        for record in parse(log):
            output.writerow(record)
            count += 1
    if not count:
        raise SystemExit("No performance samples found")


if __name__ == "__main__":
    main()
