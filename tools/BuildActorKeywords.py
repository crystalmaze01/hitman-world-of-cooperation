"""Discover authored actor-specific keyword mutations on mounted mission graphs."""
from collections import Counter, defaultdict
from pathlib import Path
import argparse
import csv
import re
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from ActorVariationAssets import variants
from CheckActSequences import local, fields
from CheckTalkPrompts import load_asset

KEYWORD = "001E5B4441A2D74B"
PROXY = "00FAB6FE9F2C68C9"
ROLE = "0056529428461BF5"


def holder_label(graph, types, settings):
    root = graph["rootEntityIndex"]
    if len(types) != 2 or types[root] != "0031B66C16E8815D" or types[1-root] != KEYWORD:
        return None
    target = settings[1-root]
    if (local(target.get("m_rHolder"), 2) != root or target.get("m_aHolders")
            or any(graph.get(t) for t in ("pinConnections", "inputPinForwardings", "outputPinForwardings"))):
        return None
    return target.get("m_sKeyword")


def links(graph, types, settings, holders):
    n = len(types)
    actors = defaultdict(list)
    for table in ("pinConnections", "inputPinForwardings"):
        for e in graph.get(table, []):
            i, j = e["fromID"], e["toID"]
            if e["toPinName"] == "SetIActor" and 0 <= j < n and types[j] == PROXY:
                valid = (table == "pinConnections" and 0 <= i < n and types[i] == ROLE
                         and e["fromPinName"] == "OnIActorChanged" and e["constantPinValue"]["$type"] == "void")
                actors[j].append(i if valid else None)
    for e in graph["pinConnections"]:
        i, j = e["fromID"], e["toID"]
        if not (0 <= i < n and 0 <= j < n and types[j] == PROXY and e["toPinName"] in ("AddKeyword", "RemoveKeyword")):
            continue
        def skipped(reason):
            return i, j, None, None, "", reason
        if types[i] != KEYWORD or e["fromPinName"] != "Keyword" or e["constantPinValue"]["$type"] != "void":
            yield skipped("indirect source")
            continue
        kw = settings[i]
        label = kw.get("m_sKeyword")
        holder = local(kw.get("m_rHolder"), n)
        if holder is not None:
            if label or settings[holder].get("m_aHolders"):
                yield skipped("additional holder")
                continue
            label = holders.get(types[holder])
        if not label or not re.fullmatch(r"[a-zA-Z0-9_ -]{1,96}", label):
            yield skipped("unresolved keyword")
            continue
        actor = local(settings[j].get("m_rActor"), n)
        role = None
        if actors[j]:
            if len(actors[j]) != 1 or actors[j][0] is None or actor is not None:
                yield skipped("ambiguous actor assignment")
                continue
            role = actors[j][0]
            options = settings[role].get("m_aActors", [])
            if len(options) == 1:
                actor = local(options[0], n)
        if actor is None or actor in (i, j, role):
            yield skipped("no unique local actor")
            continue
        yield i, j, actor, role, label, e["toPinName"]


def generate(folder, helpers, include, report):
    holders = {}
    for meta in helpers.rglob("*.TEMP.meta"):
        k = meta.name[:16]
        if not (helpers / (k+".TEMP.json")).is_file():
            continue
        graph, types, parts = load_asset(helpers, {k: meta}, k)
        name = holder_label(graph, types, [fields(p) for p in parts])
        if name:
            holders[k] = name
    records, rows = {}, []
    for (key, archive, bp, mount), graph, types, parts in variants(folder):
        ids = [node["entityId"] for node in graph["subEntities"]]
        root = ids[graph["rootEntityIndex"]]
        counts = Counter(ids)
        for i, j, actor, role, label, result in links(graph, types, [fields(p) for p in parts], holders):
            source, proxy = ids[i], ids[j]
            target = 0 if actor is None else ids[actor]
            role_id = 0 if role is None else ids[role]
            if actor is not None:
                if any(not ids[x] or counts[ids[x]] != 1 for x in (i, j, actor, role) if x is not None):
                    raise ValueError(f"{key} non-unique topology")
                identity = root, source, proxy, result
                spec = root, source, proxy, target, role_id, label, result
                if records.setdefault(identity, spec) != spec:
                    raise ValueError(f"{key} conflicting topology")
            rows.append((key,archive,bp,mount,f"{source:016X}",f"{proxy:016X}",f"{target:016X}",f"{role_id:016X}",label,result))
    lines = []
    for *ids, label, action in sorted(records.values()):
        data = ",".join(f"0x{x:016X}ull" for x in ids)
        lines.append('{' + data + f',"{label}","{action}"' + '},\n')
    if not lines:
        raise ValueError("no actor keyword edges")
    include.write_bytes("".join(lines).encode())
    with report.open("w", newline="", encoding="utf-8") as file:
        writer=csv.writer(file, delimiter="\t", lineterminator="\n")
        writer.writerow("template mount blueprint bp_mount source proxy actor role keyword result".split())
        writer.writerows(sorted(rows))
    print(len(rows), "reviewed,",len(lines),"bindings,",sum(bool(s[4]) for s in records.values()),"role bindings,",
          len({s[5] for s in records.values()}),"labels,",len({r[0] for r in rows if r[8]}),"templates")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    for name in ("folder", "helpers", "include", "report"):
        cli.add_argument(name, type=Path)
    generate(**vars(cli.parse_args()))
