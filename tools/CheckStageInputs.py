"""Audit how stock stages connect public condition properties to native gates."""
import argparse
from collections import Counter
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from CheckStoryTerminals import fields, load_graphs


# Stock input component to the local result gate, also used in StoryProgress.h.
GATES = {
    0x7A3CF89D6F4FFD61: 0xAB5B526C4CD8B707,
    0x8F7F67608FD39DC9: 0xADCFA59955A6BCF8,
    0x8EB9CE6306A06530: 0x977C89769F68DA77,
    0x2DD21F9CFE34FAB2: 0x3FABED09A54C2FAA,
    0x7CA02802F4029756: 0x6C0BF832238BA9BD,
}


def definitions(graphs):
    result = {}
    for key, (nodes, parts, _) in graphs.items():
        gates = {n["entityId"] for n in nodes}
        by_child = {}
        for node in nodes:
            for alias in node["propertyAliases"]:
                i = alias["entityID"]
                if 0 <= i < len(nodes) and GATES.get(nodes[i]["entityId"]) in gates:
                    by_child.setdefault(i, {})[alias["sAliasName"]] = alias["sPropertyName"]
        for i, aliases in by_child.items():
            if "m_aValues" in aliases:
                result.setdefault(key, []).append((
                    GATES[nodes[i]["entityId"]], aliases["m_aValues"],
                    aliases.get("m_eEvaluation"), fields(parts[i]).get("m_eEvaluation")))
    return result


def audit(graphs):
    templates = definitions(graphs)
    counts = Counter()
    for resource, (_, parts, deps) in graphs.items():
        for component in parts:
            idx = component["entityTypeResourceIndex"]
            if not 0 <= idx < len(deps) or deps[idx] not in templates:
                continue
            props = fields(component)
            for gate, name, mode_name, default in templates[deps[idx]]:
                entries = props.get(name)
                if not isinstance(entries, list) or not entries:
                    continue
                evaluation = props.get(mode_name, default)
                mode = "ALL" if evaluation == "ALL" else "runtime default" if evaluation is None else str(evaluation)
                counts[(resource, f"{gate:016X}", name, mode)] += 1
    return counts


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path)
    graphs = load_graphs(parser.parse_args().assets)
    counts = audit(graphs)
    print("resource\tgate\tinput\tauthored_evaluation\tinstances")
    for row, count in sorted(counts.items()):
        print(*row, count, sep="\t")
    print(f"asset_pairs={len(graphs)} populated_stage_inputs={sum(counts.values())} "
          f"explicit_all={sum(n for row,n in counts.items() if row[-1]=='ALL')} "
          f"runtime_default={sum(n for row,n in counts.items() if row[-1]=='runtime default')} "
          f"explicit_non_all={sum(n for row,n in counts.items() if row[-1] not in ('ALL','runtime default'))}")
    print("Template-level wiring. A populated input does not establish a mandatory writer or a live binding.")
    raise SystemExit(0 if counts else 1)
