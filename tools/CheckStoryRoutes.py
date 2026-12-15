"""Audit authored StateControl membership and conversation-to-route edges in local HM3 assets."""
import argparse
import csv
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from CheckStoryAssets import dependencies
from CheckStoryTerminals import fields

CONTROL = "004A506E4BEDA3A8"
PLAIN = "00ACDF63850AA49C"
CONDITIONAL = "00C7F5C37FE44773"


def read(path):
    return json.loads(path.read_bytes())


def inspect(directory, export):
    metadata = {p.name[:16]: p for p in directory.rglob("*.TEMP.meta")}
    def load(key):
        deps = dependencies(metadata[key])
        template = read(directory / (key + ".TEMP.json"))
        bp = deps[template["blueprintIndexInResourceHeader"]]
        file = directory / (bp + ".TBLU.json")
        if not file.exists():
            return None
        graph = read(file)
        nodes, parts = graph["subEntities"], template["subEntities"]
        if len(nodes) != len(parts):
            raise ValueError(f"{key}: mismatched node counts")
        return graph, nodes, parts, [deps[p["entityTypeResourceIndex"]] for p in parts]

    for key, leaf, kind in ((PLAIN, 0x101C483D6AC6D733, "SetCurrent"),
                            (CONDITIONAL, 0xC072441F5D8771FB, "Poll")):
        graph, nodes, _, _ = load(key)
        root = graph["rootEntityIndex"]
        member = next(i for i, n in enumerate(nodes) if n["entityId"] == leaf)
        receiver = member if key == PLAIN else next(i for i, n in enumerate(nodes) if n["entityId"] == 0x170314133F7732BE)
        assert any(p["fromID"] == root and p["toID"] == receiver and p["fromPinName"] == "SetTrue" and p["toPinName"] == kind
                   for p in graph["inputPinForwardings"])
        assert any(p["fromID"] == member and p["toID"] == root and p["fromPinName"] == "OnCurrent" and p["toPinName"] == "OnTrue"
                   for p in graph["outputPinForwardings"])
        if key == CONDITIONAL:
            assert any(p["fromID"] == receiver and p["toID"] == member and p["fromPinName"] == "PollFalse"
                       and p["toPinName"] == "SetCurrent" for p in graph["pinConnections"])
        assert ["ZStateEntity", member] in nodes[root]["exposedInterfaces"]
        assert {"sAliasName":"m_bIsCurrent","sPropertyName":"m_bIsCurrent","entityID":member} in nodes[root]["propertyAliases"]
    graph, nodes, _, _ = load(CONTROL)
    i = next(i for i, n in enumerate(nodes) if n["entityId"] == 0xF7AC3D1BFC1A37A5)
    assert {"entityID":i,"sPropertyName":"m_States","sAliasName":"m_States"} in nodes[graph["rootEntityIndex"]]["propertyAliases"]

    dialogue = {}
    def receipt(asset):
        if asset not in dialogue:
            data = load(asset) if asset in metadata else None
            if data:
                g, n, _, _ = data
                dialogue[asset] = [f"{n[e['fromID']]['entityId']:016X}/{e['fromPinName']}" for e in g["outputPinForwardings"]
                    if e["toID"] == g["rootEntityIndex"] and e["toPinName"] == "OnDone" and
                    e["fromPinName"] in ("OnDone","OnTrue") and e["constantPinValue"]["$type"] == "void"]
            else:
                dialogue[asset] = []
        return dialogue[asset]

    rows = []
    for key in sorted(metadata):
        if not (directory / (key + ".TEMP.json")).is_file():
            continue
        data = load(key)
        if not data:
            continue
        g, nodes, parts, types = data
        def local(v):
            idx = v.get("entityIndex",-1)
            return idx if v.get("externalSceneIndex",-1) == -1 and not v.get("exposedEntity") and 0 <= idx < len(nodes) else None
        groups, choices, owners, ambiguous = {}, {}, {}, set()
        for e in g["pinConnections"]:
            a, b = e["fromID"], e["toID"]
            if not (0 <= a < len(nodes) and 0 <= b < len(nodes) and types[b] in (PLAIN,CONDITIONAL)):
                continue
            if (e["fromPinName"],e["toPinName"]) == ("OnDone","SetTrue") and e["constantPinValue"]["$type"] == "void" and "47" in fields(parts[a]):
                choices.setdefault(a, []).append(b)
        for i, t in enumerate(types):
            if t != CONTROL:
                continue
            native = fields(parts[i])
            members = [local(v) for v in native.get("m_States",[])]
            if not (2 <= len(members) <= 128 and len(set(members)) == len(members) and
                    all(j is not None and types[j] in (PLAIN,CONDITIONAL) for j in members)):
                continue
            for j in members:
                if j in owners:
                    ambiguous.add(j)
                owners[j] = i
            gate = native.get("m_rEnableCondition")
            parent = local(gate) if gate else None
            if gate and parent is None and (gate.get("externalSceneIndex",-1) != -1 or gate.get("entityIndex",-1) != -1):
                continue
            groups[i] = members, parent
        reliable = {}
        for speaker, targets in choices.items():
            if len(targets) == 1:
                reliable.setdefault(targets[0], []).extend((speaker, pin) for pin in receipt(types[speaker]))
        groups = {i: (ms,p) for i,(ms,p) in groups.items() if not ambiguous.intersection(ms)}
        admitted = {i for i,(ms,p) in groups.items() if p is None and
                    ({types[j] for j in ms} == {PLAIN,CONDITIONAL} or any(reliable.get(j) for j in ms))}
        while True:
            new = {i for i,(_,p) in groups.items() if p not in ambiguous and owners.get(p) in admitted}
            if new <= admitted:
                break
            admitted.update(new)
        for i in sorted(admitted):
            ms,p = groups[i]
            for j in ms:
                sources = reliable.get(j,[])
                rows.append((key, f"{nodes[i]['entityId']:016X}", nodes[i]["entityName"],
                    f"{nodes[j]['entityId']:016X}", nodes[j]["entityName"], "conditional" if types[j]==CONDITIONAL else "ordinary",
                    "" if p is None else f"{nodes[p]['entityId']:016X}",
                    ",".join(f"{nodes[a]['entityId']:016X}>{w}" for a,w in sources)))
    with export.open("w",encoding="utf-8",newline="") as stream:
        writer=csv.writer(stream,delimiter="\t",lineterminator="\n")
        writer.writerow(("template","controller","controller_name","member","member_name","type","enabled_by_member","guest_conversation_and_receipt"))
        writer.writerows(rows)
    def require(k, c, name):
        return next(r for r in rows if r[0]==k and r[1]==c and r[4]==name)
    sap = "00506E5E344E8BEB"
    require(sap,"D9BD96BD41BA4712","_SILVIO_LOOP")
    grave = require(sap,"D9BD96BD41BA4712","_GRAVE")
    assert {r[4] for r in rows if r[0]==sap and r[6]==grave[3]} >= {"_GRAVE_GOING","_GRAVE_LEAVING"}
    require("006D465C6F70C066","1E41F0ABF780F0E0","CatWalk")
    require("009AAFAC5EA2ABC8","7C7BED5E44C7178A","SAUNA_A")
    dart = [r for r in rows if r[0]=="004F945201F83AB1" and r[-1] and r[4] in ("Emma","Butler","Suicide")]
    assert len(dart)==3 and len({r[1] for r in dart})==1
    sources = [{p.split(">")[0] for p in r[-1].split(",")} for r in dart]
    assert all(len(s) == 1 for s in sources) and len(set.union(*sources)) == 3
    controls=len({(r[0],r[1]) for r in rows})
    templates=len({r[0] for r in rows})
    print(f"PASS {controls} controllers, {len(rows)} branch memberships, {templates} extracted templates.")
    print("PASS Sapienza golf loop/grave and both grave child states; Paris Helmut catwalk; Hokkaido Yuki sauna.")
    print("PASS three alternative Dartmoor outcomes in one native controller, each with a distinct native dialogue completion receipt.")
    print("Source topology only; runtime root binding and native playback require paired gameplay.")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("assets", type=Path)
    cli.add_argument("table", type=Path)
    args = cli.parse_args()
    inspect(args.assets,args.table)
