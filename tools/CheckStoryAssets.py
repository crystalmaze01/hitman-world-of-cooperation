"""Cross-check authored stage inputs and success edges in local extracted TEMP/TBLU assets."""
import argparse
import collections
import json
from pathlib import Path
import struct


def dependencies(path):
    raw = path.read_bytes()
    if len(raw) < 48:
        return []
    count = struct.unpack_from("<I", raw, 44)[0] & 0x3fffffff
    if len(raw) != 48 + 9 * count:
        return []
    return [f"{value:016X}" for value, in struct.iter_unpack("<Q", raw[48+count:])]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path)
    folder = parser.parse_args().assets
    meta = {p.name[:16]: p for p in folder.rglob("*.TEMP.meta")}
    names, children, arrays = {}, {}, {}
    writers, roots = [], collections.defaultdict(set)
    excluded_stages = set()
    pairs = 0
    for path in sorted(folder.glob("*.TEMP.json")):
        resource = path.name[:16]
        if resource not in meta:
            continue
        deps = dependencies(meta[resource])
        t = json.loads(path.read_bytes())
        blueprint = t["blueprintIndexInResourceHeader"]
        if not 0 <= blueprint < len(deps):
            continue
        bp = folder / (deps[blueprint] + ".TBLU.json")
        if not bp.exists():
            continue
        graph = json.loads(bp.read_bytes())
        nodes, templates = graph["subEntities"], t["subEntities"]
        if len(templates) != len(nodes) or any(a["logicalParent"] != b["logicalParent"] for a,b in zip(nodes,templates)):
            raise ValueError(f"mismatched asset pair {resource}")
        pairs += 1
        ids = [(resource, e["entityId"]) for e in nodes]
        external = t["externalSceneTypeIndicesInResourceHeader"]

        def resolve(value):
            if isinstance(value, list):
                for v in value:
                    yield from resolve(v)
            elif isinstance(value, dict) and not value.get("exposedEntity"):
                idx = value.get("entityIndex", -1)
                other = value.get("externalSceneIndex", -1)
                if other == -1 and 0 <= idx < len(ids):
                    yield ids[idx]
                elif 0 <= other < len(external) and 0 <= external[other] < len(deps):
                    yield deps[external[other]], value["entityID"]

        for key, node, template in zip(ids, nodes, templates):
            names[key] = node["entityName"]
            for prop in template["propertyValues"] + template["postInitPropertyValues"]:
                name = prop["nPropertyID"]
                value = prop["value"]["$val"]
                if name in ("Completed", "Unlocked", "CompletedConditions", "UnlockConditions", "UnlockConditions01"):
                    roots[key].update(resolve(value))
                elif name in ("m_aFailedStages","m_aDisabledStages"):
                    excluded_stages.update(resolve(value))
                elif name in ("m_aValues", "m_rValueEntity"):
                    children.setdefault(key, []).extend(resolve(value))
                elif name == "m_aValueEntities":
                    arrays[key] = list(resolve(value))
        for pin in graph["pinConnections"]:
            if 0 <= pin["fromID"] < len(ids) and 0 <= pin["toID"] < len(ids):
                writers.append((ids[pin["toID"]],pin["toPinName"],pin["fromPinName"]))

    results, resets = set(), set()
    for dest, action, signal in writers:
        targets = arrays.get(dest,[dest])
        if action in ("Toggle","SetFalse","SetValue"):
            resets.update(targets)
        elif action == "SetTrue" and signal in ("OnDone","Completed","OnCompleted","OnSuccess") and len(targets)==1:
            results.update(targets)
    def reachable(inputs):
        todo = list(inputs)
        seen = set()
        while todo:
            key = todo.pop()
            if key not in seen:
                seen.add(key)
                todo.extend(children.get(key,()))
        return seen

    blocked = reachable({p for stage in excluded_stages for p in roots.get(stage,())})
    by_resource = collections.defaultdict(set)
    for (resource,stage), inputs in roots.items():
        if (resource,stage) not in excluded_stages:
            by_resource[resource].update(inputs)
    total = 0
    for source, inputs in sorted(by_resource.items()):
        seen = reachable(inputs)
        found = sorted((seen & results)-resets-blocked)
        total += len(found)
        if inputs:
            print(source, len(inputs), len(found), *[names.get(k,"?") for k in found[:5]], sep="\t")
    print(f"asset pairs={pairs} positive dependency/writer intersections={total}")
    print("Static graph intersections only. Native reflection, exclusions and player gameplay require a running game.")
    return 0 if pairs and total else 1


if __name__ == "__main__":
    raise SystemExit(main())
