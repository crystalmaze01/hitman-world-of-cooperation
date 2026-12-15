"""Trace stock OpportunityStep.Unlocked references and named exports in local scene assets."""
import argparse
from collections import Counter
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from CheckStoryAssets import dependencies
from CheckStoryTerminals import fields

GETTER = 0x4B281F9344171303
PUBLIC_COMPLETED = 0x84D52B9F0A924818
REVEAL = 0x25848D6C2CD1A7CD
PUBLIC_REVEAL = 0x78F2E47DD07A655A


def read_graphs(directory):
    meta = {p.name[:16]: p for p in directory.rglob("*.TEMP.meta")}
    graphs = {}
    for path in directory.glob("*.TEMP.json"):
        key = path.name[:16]
        if key not in meta:
            continue
        data = json.loads(path.read_bytes())
        deps = dependencies(meta[key])
        i = data["blueprintIndexInResourceHeader"]
        if not 0 <= i < len(deps):
            continue
        blueprint = directory / (deps[i] + ".TBLU.json")
        if not blueprint.exists():
            continue
        bp = json.loads(blueprint.read_bytes())
        nodes, parts = bp["subEntities"], data["subEntities"]
        root = bp["rootEntityIndex"]
        if len(nodes) != len(parts) or not 0 <= root < len(parts):
            raise ValueError(f"{key}: incomplete graph")
        types = [deps[p["entityTypeResourceIndex"]] if 0 <= p["entityTypeResourceIndex"] < len(deps)
                 else None for p in parts]
        graphs[key] = (nodes, parts, types, root)
    return graphs


def local_index(ref, size):
    i = ref.get("entityIndex", -1)
    return i if ref.get("externalSceneIndex") == -1 and 0 <= i < size else None


def resolve(graphs, key, name, export, seen=frozenset()):
    state = key, name, export
    if key not in graphs or state in seen:
        return None
    nodes, _, types, root = graphs[key]
    seen = seen | {state}
    if export:
        slots = [slot for slot in nodes[root]["exposedEntities"] if slot["sName"] == name]
        if slots:
            if len(slots) != 1 or slots[0]["bIsArray"] or len(slots[0]["aTargets"]) != 1:
                return None
            target = slots[0]["aTargets"][0]
            idx = local_index(target, len(nodes))
            if idx is None:
                return None
            nested = target.get("exposedEntity")
            return resolve(graphs, types[idx], nested, True, seen) if nested else nodes[idx]["entityId"]
    else:
        aliases = [prop for prop in nodes[root]["propertyAliases"] if prop["sPropertyName"] == name]
        if aliases:
            if len(aliases) != 1:
                return None
            idx, prop = aliases[0]["entityID"], aliases[0]["sAliasName"]
            if not 0 <= idx < len(nodes):
                return None
            if nodes[idx]["entityId"] == GETTER and prop == "m_rValueEntity":
                return GETTER
            return resolve(graphs, types[idx], prop, False, seen)
    # A wrapper's root can itself be a stock template that inherits its public interface.
    return resolve(graphs, types[root], name, export, seen)


def audit(graphs, resources):
    counts = Counter()
    for resource in resources:
        nodes, parts, types, _ = graphs[resource]
        for part, kind in zip(parts, types):
            ref = fields(part).get("Unlocked")
            if not isinstance(ref, dict) or resolve(graphs, kind, "Unlocked", False) != GETTER:
                continue
            idx = local_index(ref, len(nodes))
            if idx is None:
                role = "external or unbound"
            elif not ref.get("exposedEntity"):
                role = "direct local reference"
            elif any(s["sName"] == ref["exposedEntity"] for s in nodes[idx]["exposedEntities"]):
                role = "instance-specific export"
            else:
                target = resolve(graphs, types[idx], ref["exposedEntity"], True)
                role = {PUBLIC_COMPLETED: "stock unlocked-and-completed",
                        PUBLIC_REVEAL: "stock revealed-or-known", REVEAL: "stock reveal latch"}.get(target, "other or unresolved export")
            counts[resource, role] += 1
    return counts


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path)
    parser.add_argument("--lookup", type=Path, action="append", default=[],
                        help="Additional template definitions; only references in the main corpus are counted")
    args = parser.parse_args()
    graphs = read_graphs(args.assets)
    resources = tuple(graphs)
    for folder in args.lookup:
        for key, definition in read_graphs(folder).items():
            if key in graphs and graphs[key] != definition:
                parser.error(f"conflicting template definitions for {key}")
            graphs[key] = definition
    counts = audit(graphs, resources)
    print("resource\tunlock_source\tinstances")
    for (resource, role), count in sorted(counts.items()):
        print(resource, role, count, sep="\t")
    totals = Counter()
    for (_, role), count in counts.items():
        totals[role] += count
    for role, count in sorted(totals.items()):
        print("TOTAL", role, count, sep="\t")
    print(f"asset_pairs={len(resources)} populated_unlock_refs={sum(counts.values())}")
    if args.lookup:
        print(f"additional_lookup_pairs={len(graphs) - len(resources)}")
    print("Static wiring only. Native pointer binding and runtime condition values require field observations.")
    raise SystemExit(0 if totals["stock unlocked-and-completed"] else 1)
