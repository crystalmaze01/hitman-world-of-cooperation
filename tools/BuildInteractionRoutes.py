"""Generate stable switch contracts from mounted TEMP/TBLU pairs. No map names."""
import argparse
import csv
from collections import Counter, defaultdict
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from ActorVariationAssets import variants
from CheckActSequences import local, fields

CONTROL = "004A506E4BEDA3A8"
PLAIN = "00ACDF63850AA49C"
SWITCH = "00B6F616BA527E4C"
TOOL = "0063B543A57D048B"
FORWARDS = {"OnTurnOn": "Out", "OnTurnOff": "Out",
            "OnInteractionAnimEvent": "AnimEvent_Generic00", "RH_Place": "RH_Place"}


def contract(graph, types, settings, owner):
    size = len(types)
    members = tuple(local(ref, size) for ref in settings[owner].get("m_States", []))
    if not 2 <= len(members) <= 4 or len(set(members)) != len(members) or any(
            x is None or types[x] != PLAIN for x in members):
        return "complex or unresolved membership", ()
    gate = settings[owner].get("m_rEnableCondition")
    if gate and (gate.get("entityIndex", -1) != -1 or gate.get("externalSceneIndex", -1) != -1):
        return "nested controller", ()
    edges = graph["pinConnections"]
    signals = defaultdict(dict)
    audio = set()
    for e in edges:
        i, pin, j, dest = (e[k] for k in ("fromID", "fromPinName", "toID", "toPinName"))
        if i in members and dest in {"Start", "Trigger", "Execute"}:
            return "timed sequence or action", ()
        if not (0 <= i < size and dest == "SetTrue" and j in members):
            continue
        if types[i] not in {SWITCH, TOOL}:
            continue
        if (pin not in FORWARDS or (types[i] == SWITCH) != pin.startswith("OnTurn")
                or e["constantPinValue"]["$type"] != "void" or pin in signals[i]):
            return "unsupported or duplicate command", ()
        fanout = [x for x in edges if x["fromID"] == i and x["fromPinName"] == pin and x["toPinName"] == "SetTrue"]
        if len(fanout) != 1:
            return "ambiguous command", ()
        signals[i][pin] = j
    if not any(types[i] == SWITCH for i in signals):
        return "no direct switch", ()
    # Audio_Ended can run slightly ahead on the guest. Such a return to
    # idle must not restart a previously heard recording for this revision.
    for e in edges:
        if e["fromID"] in members and e["toPinName"] == "Start_Audio":
            for end in edges:
                if (end["fromID"] == e["toID"] and end["fromPinName"] == "Audio_Ended"
                        and end["toPinName"] == "SetTrue" and end["toID"] in members):
                    audio.add((e["fromID"], end["toID"]))
    rows = []
    for i, outs in signals.items():
        guards = {local(ref, size) for name in ("VisibilityConditions", "UsabilityConditions")
                  for ref in settings[i].get(name, [])} & set(members)
        if set(outs) == {"OnTurnOn", "OnTurnOff"}:
            if len(set(outs.values())) != 2 or not guards.issubset({outs["OnTurnOff"]}):
                return "ambiguous toggle", ()
            sources = {"OnTurnOn": outs["OnTurnOff"], "OnTurnOff": outs["OnTurnOn"]}
        elif (len(guards) == 1 and len(set(outs.values())) == 1 and
              not guards.intersection(outs.values()) and "OnTurnOff" not in outs):
            sources = dict.fromkeys(outs, next(iter(guards)))
        else:
            return "no unique prior state", ()
        for pin, target in outs.items():
            prior = sources[pin]
            rows.append((owner, i, prior, target, members, pin, FORWARDS[pin], (target, prior) in audio))
    return "bound", tuple(sorted(rows))


def generate(folder, include, report):
    records, audit = {}, []
    for (key, archive, bp, mount), graph, types, parts in variants(folder):
        settings = [fields(p) for p in parts]
        ids = [n["entityId"] for n in graph["subEntities"]]
        root = ids[graph["rootEntityIndex"]]
        count = Counter(ids)
        for owner, t in enumerate(types):
            if t != CONTROL:
                continue
            reason, rows = contract(graph, types, settings, owner)
            items = []
            for ctl, src, prior, dst, members, pin, inner, audio in rows:
                if any(count[ids[i]] != 1 or not ids[i] for i in (ctl, src, *members)):
                    raise ValueError(f"{key} ambiguous local identifiers")
                items.append((root, ids[ctl], ids[src], ids[prior], ids[dst],
                              tuple(ids[i] for i in members), pin, inner, audio))
            sig = root, ids[owner]
            if records.setdefault(sig, items) != items:
                raise ValueError(f"{key} inconsistent variants for {sig}")
            audit.append((key, archive, bp, mount, f"{ids[owner]:016X}", reason, len(rows)))
    hx = lambda value: f"0x{value:016X}ull"
    lines = []
    for sig, items in sorted(records.items()):
        for root, ctl, source, prior, target, members, pin, inner, audio in items:
            head = ",".join(map(hx, (root, ctl, source, prior, target)))
            body = ",".join(map(hx, members))
            lines.append(f'{{{head},{{{body}}},"{pin}","{inner}",{str(audio).lower()}}},\n')
    if not lines:
        raise ValueError("no compatible controllers")
    include.write_bytes("".join(lines).encode())
    with report.open("w", encoding="utf-8", newline="") as out:
        writer = csv.writer(out, delimiter="\t", lineterminator="\n")
        writer.writerow(("template", "mount", "blueprint", "bp_mount", "controller", "result", "signals"))
        writer.writerows(sorted(audit))
    print(f"{len(audit)} controller placements, {sum(bool(v) for v in records.values())} distinct contracts, {len(lines)} output pins")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("folder", "include", "report"):
        parser.add_argument(name, type=Path)
    generate(**vars(parser.parse_args()))
