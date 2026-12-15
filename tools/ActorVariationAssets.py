"""Classify placed animation writers and the native signals that select them."""
import argparse
import csv
import json
from collections import Counter, defaultdict
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from CheckStoryAssets import dependencies
from CheckTalkSetters import local
from CheckStoryTerminals import fields
from CheckVariationSetters import NATIVE_SETTER, pure_preset


def variants(folder):
    for line in (folder / "variants.tsv").read_text().splitlines():
        key, archive, bp, mount = line.split()
        loc = folder / Path(archive).stem
        meta, = loc.rglob(key + ".TEMP.meta")
        deps = dependencies(meta)
        temp = json.loads((loc / (key + ".TEMP.json")).read_bytes())
        graph = json.loads((folder / Path(mount).stem / (bp + ".TBLU.json")).read_bytes())
        parts = temp["subEntities"]
        if deps[temp["blueprintIndexInResourceHeader"]] != bp or (
                [n["logicalParent"] for n in graph["subEntities"]] != [p["logicalParent"] for p in parts]):
            raise ValueError(f"{key}: template and blueprint disagree")
        yield (key, archive, bp, mount), graph, [deps[p["entityTypeResourceIndex"]] for p in parts], parts


def placed(graph, types, parts, factories):
    incoming = defaultdict(list)
    for table in ("pinConnections", "inputPinForwardings"):
        for edge in graph[table]:
            incoming[edge["toID"]].append((table, edge))
    nodes = graph["subEntities"]
    for i, t in enumerate(types):
        if t not in factories:
            continue
        actor_ref = fields(parts[i]).get("m_rActor", {})
        actor = local(actor_ref, len(types))
        writers = incoming[i]
        sets = [(tab, e) for tab, e in writers if e["toPinName"] == "Set"]
        retargets = [(tab, e) for tab, e in writers if e["toPinName"] == "SetIActor"]
        external = int(actor_ref.get("entityID", 0)) if isinstance(actor_ref, dict) and actor_ref.get("externalSceneIndex", -1) >= 0 else 0
        yield i, actor, external, sets, retargets


def audit(owners, preset_assets, destination):
    valid, mixed = set(), set()
    for (key, *_), g, t, _ in variants(preset_assets):
        (valid if pure_preset(g, t) else mixed).add(key)
    factories = (valid - mixed) | {NATIVE_SETTER}
    rows = []
    for identity, graph, types, parts in variants(owners):
        nodes = graph["subEntities"]
        for i, actor, external, sets, dynamic in placed(graph, types, parts, factories):
            name = lambda j: f"{nodes[j]['entityId']:016X}"
            def signals(edges):
                return "|".join(f"{tab}.{e['fromPinName']}.{e['constantPinValue']['$type']}" for tab, e in edges)
            rows.append((*identity, name(i), types[i], name(actor) if actor is not None else "", f"{external:016X}" if external else "",
                         types[actor] if actor is not None else "", signals(sets), signals(dynamic), len(dynamic)))
    with destination.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream, delimiter="\t", lineterminator="\n")
        writer.writerow(("template","archive","blueprint","blueprint_archive","writer","factory","actor","external_actor","actor_factory","set_inputs","actor_inputs","actor_input_count"))
        writer.writerows(sorted(rows))
    count = Counter("local" if r[6] else "external" if r[7] else "unresolved" for r in rows)
    print(f"{len(rows)} mounted writer placements, {count['local']} local actor references, {count['external']} external, {count['unresolved']} unresolved")
    print("Explicit SetIActor inputs:", sum(bool(r[-1]) for r in rows))


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ("owners","presets","report"):
        cli.add_argument(name, type=Path)
    args = cli.parse_args()
    audit(args.owners, args.presets, args.report)
