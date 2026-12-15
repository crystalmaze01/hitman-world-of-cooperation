"""Relate installed scenes to candidate actor keyword edges. Static upper bound only."""
import argparse
from collections import Counter, defaultdict, deque
import csv
import json
from pathlib import Path
import struct
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from MissionInventory import archives, read_table, resource


def templates(runtime):
    families = defaultdict(dict)
    for chunk, patch, path in archives(runtime):
        family = families[chunk]
        with path.open("rb") as stream:
            removed, entries, length = read_table(stream, path, patch)
            for key, in struct.iter_unpack("<Q", removed):
                family.pop(key, None)
            info = stream.read(length)
            offset = 0
            for key, in struct.iter_unpack("<Q12x", entries):
                kind, span = struct.unpack_from("<4sI", info, offset)
                end = offset + 24 + span
                family.pop(key, None)
                if kind == b"PMET":
                    refs = b""
                    if span:
                        count = struct.unpack_from("<I", info, offset+24)[0] & 0x3fffffff
                        if span != 4 + 9 * count:
                            raise ValueError(f"{path.name} unexpected reference layout")
                        refs = info[offset+28+count:end]
                    family[key] = (path.name, refs)
                offset = end
            if offset != length or length != len(info):
                raise ValueError(f"{path.name} truncated resource table")
    return families


def closure(families, targets):
    # Union of possible package families. Preserve differences in mounts and
    # never treat a tombstoned or replaced asset as a proven runtime binding.
    nodes = set().union(*(set(family) for family in families.values()))
    parents, paths = defaultdict(set), defaultdict(set)
    for family in families.values():
        for key, (mount, refs) in family.items():
            if key in targets:
                paths[key].add((key, mount))
            for child, in struct.iter_unpack("<Q", refs):
                if child in nodes:
                    parents[child].add(key)
    queue = deque(paths)
    while queue:
        child = queue.popleft()
        for parent in parents.get(child, ()):
            if not paths[child].issubset(paths[parent]):
                paths[parent].update(paths[child])
                queue.append(parent)
    return paths


def coverage(runtime, report, results):
    inventory = json.loads((results / "missions.json").read_bytes())
    with report.open(encoding="utf-8", newline="") as stream:
        edges = defaultdict(Counter)
        for row in csv.DictReader(stream, delimiter="\t"):
            key = int(row["template"], 16)
            edges[key, row["mount"]]["accepted" if row["keyword"] else "skipped"] += 1
    paths = closure(templates(runtime), {key for key, _ in edges})
    with (results / "mission-route-exit.tsv").open(encoding="utf-8-sig") as file:
        trials = list(csv.reader(file, delimiter="\t"))
    missions = [*inventory["missions"], *inventory["unlisted_scene_roots"]]
    if len(missions) != len(trials):
        raise ValueError("incomplete descriptor trials")
    totals = Counter()
    with (results / "keyword-missions.tsv").open("w", encoding="utf-8", newline="") as dest:
        writer = csv.writer(dest, delimiter="\t", lineterminator="\n")
        writer.writerow("location contract scene session_harness matched_edges skipped_edges unreviewed_mounts native_status reason possible_templates".split())
        for row, (ident, trial) in zip(missions, trials):
            if row.get("contract", row.get("id")) != ident:
                raise ValueError("descriptor order mismatch")
            roots = [row["scene"], *row.get("bricks", [])]
            found = set().union(*(paths.get(resource(n), set()) for n in roots if n))
            support = sum(edges[x]["accepted"] for x in found if x in edges)
            skipped = sum(edges[x]["skipped"] for x in found if x in edges)
            other = len(found - edges.keys())
            if row.get("missing_resources"):
                status, reason = "BLOCKED", "missing resource"
            elif support:
                status, reason = "PARTIALLY IMPLEMENTED", "static candidate, live role untested"
            elif other:
                status, reason = "BLOCKED", "different mounted version"
            elif skipped:
                status, reason = "NOT IMPLEMENTED", "only excluded edges"
            else:
                status, reason = "BLOCKED", "no static path in audited set"
            totals[reason] += 1
            targets = "|".join(f"{key:016X}@{mount}" for key, mount in sorted(found))
            writer.writerow([row.get("location", ""), ident, row["scene"], trial, support, skipped,
                             other, status, reason, targets])
    print("descriptors", len(missions), "possible TEMP paths only", dict(totals))


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ("runtime", "report", "results"):
        cli.add_argument(name, type=Path)
    coverage(**vars(cli.parse_args()))
