"""Cross-check simulated starts against BuildActPhases placements and SMF patches."""
from collections import Counter
import csv
import hashlib
from pathlib import Path
import sys


def read_table(path):
    data = path.read_bytes()
    text = data.decode("utf-16" if data.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig")
    return list(csv.DictReader(text.splitlines(), delimiter="\t"))


def link(placements, observations, output):
    rows = read_table(placements)
    placed = {}
    for row in rows:
        key = "/".join([row["mission_template"], row["drama"].lower(), "phase native"])
        mode = hashlib.blake2b(key.encode(), digest_size=8, person=b"WOC profession").hexdigest()
        if mode in placed:
            raise ValueError(f"duplicate mode {mode}")
        placed[mode] = row
    samples = read_table(observations)
    if not samples or {r["mode"] for r in samples} != placed.keys():
        raise ValueError("Placement and simulation groups differ")
    folder = Path(__file__).resolve().parents[1] / "content/StoryActPhases/content"
    templates = {}
    for mode, row in placed.items():
        resource = row["mission_template"]
        if resource not in templates:
            matches = list(folder.rglob(resource + ".entity.patch.json"))
            if not matches:
                raise ValueError(f"missing patch {resource}")
            templates[resource] = [p.read_text("utf-8-sig") for p in matches]
        patches = [s for s in templates[resource] if mode in s and row["drama"].lower() in s]
        if not patches:
            raise ValueError(f"missing drama or mode in {resource}")
        phases = [r for r in samples if r["mode"] == mode]
        if len({r["actor"] for r in phases}) != 1:
            raise ValueError(f"inconsistent actor in {mode}")
        count = int(row["acts"]) + int(row["item_fallbacks"])
        entries = {r["entry"] for r in phases}
        expected = Counter((entry, loss) for entry in entries for loss in ("0", "15"))
        if len(entries) != count or Counter((r["entry"], r["loss_pct"]) for r in phases) != expected:
            raise ValueError(f"action coverage gap in {mode}")
        if not any(all(entry in s for entry in entries) for s in patches):
            raise ValueError(f"missing relay in {resource}")
    with output.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=[*rows[0], *samples[0]], delimiter="\t", lineterminator="\n")
        writer.writeheader()
        for row in samples:
            writer.writerow({**placed[row["mode"]], **row})
    print(f"{len(templates)} templates, {len(placed)} groups, {len(samples)} simulations, no live verification")
    return int(any(r["result"] != "pass" for r in samples))


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("CheckScriptCoverage.py placements.tsv plays.tsv authored-plays.tsv")
    sys.exit(link(*map(Path, sys.argv[1:])))
