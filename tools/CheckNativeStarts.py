"""Trace the actual OnStart and state sources through the installed screenplay factories."""
import argparse
import csv
import json
from collections import defaultdict
from pathlib import Path

import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))

from BuildCompositeActs import BEHAVIOR, NATIVE
from CheckStoryAssets import dependencies


def start_children(graph, types):
    root = graph["rootEntityIndex"]
    edges = [p for p in graph["outputPinForwardings"] if p["toID"] == root and p["toPinName"] == "OnStart"]
    if not edges:
        raise ValueError("Missing OnStart")
    result = []
    for edge in edges:
        i = edge["fromID"]
        if not 0 <= i < len(types) or edge["fromPinName"] != "OnStart" or edge["constantPinValue"]["$type"] != "void":
            raise ValueError("Unsupported native OnStart forwarding")
        result.append((f"{graph['subEntities'][i]['entityId']:016x}", types[i]))
    if len(set(result)) != len(edges):
        raise ValueError("Duplicate OnStart forwarding")
    return result


def audit(folders, composites, output):
    with composites.open(encoding="utf-8", newline="") as stream:
        layouts = {r["act_template"]: r for r in csv.DictReader(stream, delimiter="\t")}
    sources = defaultdict(set)
    rows = {}
    for folder in folders:
        for line in (folder / "variants.tsv").read_text().splitlines():
            key, archive, blueprint, mount = line.split("\t")
            factory_dir = folder / Path(archive).stem
            template = json.loads((factory_dir / (key + ".TEMP.json")).read_bytes())
            graph = json.loads((folder / Path(mount).stem / (blueprint + ".TBLU.json")).read_bytes())
            deps = dependencies(next(factory_dir.rglob(key + ".TEMP.meta")))
            if deps[template["blueprintIndexInResourceHeader"]] != blueprint:
                raise ValueError(f"{key}: mismatched factory and blueprint")
            types = [deps[p["entityTypeResourceIndex"]] for p in template["subEntities"]]
            direct = start_children(graph, types)
            root = graph["subEntities"][graph["rootEntityIndex"]]
            if key in layouts:
                layout = layouts[key]
                expected = {layout["primary_child"], layout["fallback_child"]} - {""}
            else:
                expected = {f"{graph['subEntities'][a['entityID']]['entityId']:016x}" for a in root["propertyAliases"]
                            if a["sAliasName"] == "m_eState" and a["sPropertyName"] == "m_eState"}
                if len(expected) != 1:
                    raise ValueError(f"{key}: ambiguous native state")
            if {ident for ident, _ in direct} != expected:
                raise ValueError(f"{key}: native state and start signal describe different actions")
            sources[key].add(tuple(sorted(direct)))
            identity = (key, archive, blueprint, mount)
            value = tuple(sorted(direct))
            if identity in rows and rows[identity] != value:
                raise ValueError(f"{key}: conflicting native source for the same mounted pair")
            rows[identity] = value

    def trace(key, path=()):
        if key == NATIVE:
            return [()]
        if key in path or len(path) >= 8 or len(sources[key]) != 1:
            raise ValueError(f"{key}: ambiguous, cyclic or uninspected source")
        return [(ident, *tail) for ident, child in next(iter(sources[key])) for tail in trace(child, (*path, key))]

    if not sources[BEHAVIOR]:
        raise ValueError("Missing base action factory")
    with output.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream, delimiter="\t", lineterminator="\n")
        writer.writerow(("act_template", "archive", "blueprint", "blueprint_archive", "native_start_paths"))
        for key, archive, bp, mount in sorted(rows):
            writer.writerow((key, archive, bp, mount, "|".join("/".join(path) for path in trace(key))))
    print(f"{len(rows)} mounted factory/blueprint rows, {len(sources)} action factories. All accepted OnStart paths resolve to the native action providing m_eState.")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ("outer", "inner", "composites", "output"):
        cli.add_argument(name, type=Path)
    cli.add_argument("--extra", type=Path, action="append", default=[])
    args = cli.parse_args()
    audit((args.outer, args.inner, *args.extra), args.composites, args.output)
