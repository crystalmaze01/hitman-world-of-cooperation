"""Compare two coop_posecheck --startup traces, including first position timing."""
import argparse
from math import isfinite
from pathlib import Path


def entries(path):
    data = {}
    raw = path.read_bytes()
    text = raw.decode("utf-16" if raw.startswith((b"\\xff\\xfe", b"\\xfe\\xff")) else "utf-8-sig")
    for line in text.splitlines():
        if not line.startswith("entry "):
            continue
        row = dict(part.split("=", 1) for part in line.split()[1:])
        key = int(row["seed"]), int(row["actor"])
        received, shown = float(row["received"]), float(row["shown"])
        if key in data or not all(isfinite(t) for t in (received, shown)) or not 0 <= received <= shown:
            raise ValueError(f"{path.name} duplicate or out of order first pose {key}")
        data[key] = (received, shown)
    expected = {(seed, actor) for seed in (91015, 113601, 100300) for actor in range(4096, 4128)}
    if data.keys() != expected:
        raise ValueError(f"{path.name} unexpected actor set {expected ^ data.keys()}")
    return data


def compare(before, current):
    gains = []
    for key, (position, shown) in current.items():
        first, old = before[key]
        if position != first or shown > old:
            raise ValueError(f"Changed arrival or later pose for {key}")
        if shown < old:
            gains.append((round((old - shown) * 1000), key))
    for delta, (seed, actor) in sorted(gains, reverse=True)[:3]:
        print(f"seed={seed} actor={actor} earlier_ms={delta}")
    print(f"PASS first poses={len(current)} earlier={len(gains)} later=0 before_position=0")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    args = parser.parse_args()
    compare(entries(args.baseline), entries(args.candidate))
