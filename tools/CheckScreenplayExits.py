"""Inventory authored starts and exits in the inspected mission screenplay graphs."""
import argparse
import csv
from collections import Counter, defaultdict
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))

from CheckActSequences import CONTROL, DRAMA, ROLE, SCREENPLAY, STATE_GET, STATE_SET, fields, find_templates, inventory, load_asset, local


def inspect(graph, types, parts):
    nodes = graph["subEntities"]
    size = len(nodes)
    properties = [fields(p) for p in parts]

    def links(index, name):
        value = properties[index].get(name, [])
        return [local(x, size) for x in (value if isinstance(value, list) else [value])]

    def single(index, name):
        values = links(index, name)
        return values[0] if len(values) == 1 else None

    owners = defaultdict(list)
    for i, t in enumerate(types):
        if t == CONTROL:
            for state in links(i, "m_States"):
                if state is not None:
                    owners[state].append(i)
    readers = Counter(single(i, "m_rDrama") for i, t in enumerate(types) if t == DRAMA)
    follows = defaultdict(list)
    outputs = defaultdict(set)
    done_from = defaultdict(set)
    for field in ("pinConnections", "inputPinForwardings", "outputPinForwardings"):
        for p in graph[field]:
            a, b = p["fromID"], p["toID"]
            wire = (p["fromPinName"], p["toPinName"])
            if field == "pinConnections":
                follows[a, wire[0]].append((b, wire[1], p["constantPinValue"]["$type"] == "void"))
            if field != "inputPinForwardings":
                outputs[a].add(".".join(wire))
            if field != "outputPinForwardings" and wire[1] == "Done":
                done_from[b].add(wire[0])

    for drama, t in enumerate(types):
        if t != DRAMA:
            continue
        screen = single(drama, "m_rDrama")
        if screen is None or types[screen] != SCREENPLAY:
            continue
        condition = single(drama, "m_EnableConditions")
        member = single(condition, "m_rState") if condition is not None and types[condition] == STATE_GET else None
        owned = member is not None and len(owners[member]) == 1 and readers[screen] == 1
        pending = [(screen, "OnStart")]
        actions, actors, forks, stops, other_outputs = set(), set(), 0, Counter(), set()
        while pending:
            origin, signal = pending.pop()
            edges = follows[origin, signal]
            if not edges:
                stops["no start edge" if origin == screen else "no timeout edge"] += 1
                other_outputs.update(outputs[origin])
            if len(edges) > 1:
                forks += 1
            for target, pin, plain in edges:
                if not plain or not 0 <= target < size:
                    stops["payload or external target"] += 1
                elif target == screen and pin == "Done":
                    stops["screenplay Done"] += 1
                elif types[target] == STATE_SET and pin == "SetTrue":
                    destination = single(target, "m_rState")
                    same = owned and destination is not None and owners[destination] == owners[member]
                    stops["same controller state" if same else "other state"] += 1
                elif pin != "Start":
                    stops["other input " + pin] += 1
                else:
                    role = single(target, "m_pActor")
                    if role is None or types[role] != ROLE:
                        stops["start through other entity"] += 1
                        continue
                    actor = single(role, "m_aActors")
                    if actor is None:
                        stops["unresolved performer"] += 1
                        continue
                    actors.add(actor)
                    if target in actions:
                        stops["repeated action or convergence"] += 1
                        continue
                    actions.add(target)
                    pending.append((target, "OnActTimeout"))
        yield (f"{nodes[drama]['entityId']:016X}", f"{nodes[screen]['entityId']:016X}",
               owned, len(actors), len(actions), forks, "|".join(f"{p}={n}" for p, n in sorted(stops.items())),
               "|".join(sorted(other_outputs)), "|".join(sorted(done_from[screen])))


def audit(assets, destination, runtime):
    candidates = inventory(assets, "candidates.tsv")
    expected = set.intersection(*(set(find_templates(runtime, k)) for k in (CONTROL, DRAMA, SCREENPLAY, ROLE)))
    if set(map(tuple, candidates)) != expected:
        raise ValueError("Incomplete installed template inventory")
    metadata = {p.name[:16]: p for p in assets.rglob("*.TEMP.meta")}
    counts = Counter()
    stops = Counter()
    with destination.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream, delimiter="\t", lineterminator="\n")
        writer.writerow(("mission_template", "archive", "drama", "screenplay", "single_owner", "performers",
                         "timed_actions", "forks", "path_ends", "other_wired_outputs", "wired_done_sources"))
        for key, archive in candidates:
            graph, types, parts = load_asset(assets, metadata, key)
            for row in inspect(graph, types, parts):
                writer.writerow((key, archive, *row))
                counts["total"] += 1
                if row[2]:
                    counts["owned"] += 1
                    stops[row[6]] += 1
    print(f"{len(candidates)} candidate templates, {counts['total']} drama-to-screenplay placements, {counts['owned']} with one directly owned state condition")
    for ending, n in stops.most_common(12):
        print(f"{n} placements: {ending}")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ("assets", "output", "runtime"):
        cli.add_argument(name, type=Path)
    args = cli.parse_args()
    audit(args.assets, args.output, args.runtime)
