"""Inspect native opportunity terminal roles in a local set of extracted TEMP/TBLU pairs."""
import argparse
from collections import Counter
import json
from pathlib import Path

import sys

# Embedded Windows Python omits the script directory from its import path.
sys.path.insert(0, str(Path(__file__).resolve().parent))
from CheckStoryAssets import dependencies


def fields(entity):
    return {entry["nPropertyID"]: entry["value"]["$val"]
            for entry in entity["propertyValues"] + entity["postInitPropertyValues"]}


def load_graphs(directory):
    meta = {p.name[:16]: p for p in directory.rglob("*.TEMP.meta")}
    graphs = {}
    for key, path in meta.items():
        template = directory / (key + ".TEMP.json")
        if not template.exists():
            continue
        data = json.loads(template.read_bytes())
        deps = dependencies(path)
        index = data["blueprintIndexInResourceHeader"]
        if not 0 <= index < len(deps):
            continue
        blueprint = directory / (deps[index] + ".TBLU.json")
        if not blueprint.exists():
            continue
        nodes = json.loads(blueprint.read_bytes())["subEntities"]
        if len(nodes) != len(data["subEntities"]):
            raise ValueError(f"{key}: mismatched node counts")
        graphs[key] = (nodes, data["subEntities"], deps)
    return graphs


# Component identity and local availability gate from the checked stock templates.
# Instance-level property overrides may still prevent a runtime binding.
STAGE_GATES = {
    0x126065020AA4D8A3: 0x81620233EDD03C25,
    0x24606238627C9C87: 0xE9640EDF29AAE885,
    0x7C52EE2E4675ECE1: 0x41E28728769758A3,
    0x9F95843A0DB78A48: 0x59F49314C0FD97C,
    0x10F725721FEB3E90: 0xB1FCD214259C0F2C,
    0xE29571488E76F363: 0xC109028EED591E11,
}


def stage_definition(graph):
    nodes, parts, _ = graph
    candidates = []
    for node, part in zip(nodes, parts):
        expected = STAGE_GATES.get(node["entityId"])
        if expected is None:
            continue
        properties = fields(part)
        role_flags = [flag for flag in ("Finished", "Failed", "Disabled")
                      if properties.get("m_b" + flag + "Stage") is True]
        if len(role_flags) != 1:
            continue
        available = properties.get("m_rAvailableCondition", {})
        i = available.get("entityIndex", -1)
        local_gate = None
        if available.get("externalSceneIndex") == -1 and not available.get("exposedEntity") and 0 <= i < len(nodes):
            if nodes[i]["entityId"] == expected:
                local_gate = expected
        candidates.append((role_flags[0], local_gate))
    return candidates[0] if len(candidates) == 1 else (None, None)


def audit(graphs):
    definitions = {key: stage_definition(graph) for key, graph in graphs.items()}
    # This stock wrapper delegates to a single OpportunityBypass component.
    # Resolve exactly the same nested component identity as the live adapter.
    for key,(nodes,parts,deps) in graphs.items():
        for node,part in zip(nodes,parts):
            if node["entityId"]==0x289454CBA36B7704 and not definitions[key][0]:
                idx=part["entityTypeResourceIndex"]
                if 0<=idx<len(deps):
                    definitions[key]=definitions.get(deps[idx],(None,None))
    for resource, (nodes, parts, deps) in sorted(graphs.items()):
        for node, part in zip(nodes, parts):
            properties = fields(part)
            # Ignore the stock templates themselves (their stage lists are empty).
            for label in ("Finished", "Failed", "Disabled"):
                for ref in properties.get("m_a" + label + "Stages", []):
                    i = ref.get("entityIndex", -1)
                    if ref.get("externalSceneIndex") != -1 or ref.get("exposedEntity") or not 0 <= i < len(parts):
                        yield resource, node["entityId"], label, "unresolved", None
                        continue
                    idx = parts[i]["entityTypeResourceIndex"]
                    role, gate = definitions.get(deps[idx], (None, None)) if 0 <= idx < len(deps) else (None, None)
                    yield resource, node["entityId"], label, role or "unresolved", gate


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path)
    args = parser.parse_args()
    graphs = load_graphs(args.assets)
    rows = list(audit(graphs))
    counts = Counter((label, role, gate is not None) for _, _, label, role, gate in rows)
    print("listed_as\tnative_template_role\tlocal_availability_reference\tcount")
    for group, count in sorted(counts.items()):
        print(*group, count, sep="\t")
    print(f"asset_pairs={len(graphs)} controllers={len({(r, k) for r, k, *_ in rows})} stage_references={len(rows)}")
    print("Template evidence only. Local instance overrides, loaded arrays and gate identity are checked at runtime.")
