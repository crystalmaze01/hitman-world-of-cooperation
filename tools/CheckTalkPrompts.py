"""Trace stock player dialogue buttons through the installed mission resources.

The list command finds the active TEMP resources that directly depend on the
button. The check command reads those templates, their TBLUs, and the three
stock helper templates from a local ResourceTool extraction. No game assets
are written into the report.
"""
import argparse
import csv
import json
from pathlib import Path
import struct
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
from CheckStoryAssets import dependencies
from CheckStoryTerminals import fields
from CheckStoryRoutes import PLAIN, CONDITIONAL, CONTROL
from MissionInventory import archives, read_table

BUTTON = "008B83ABC045898B"
PRESS = "00DFE6F696D67486"
SUB = "00C86E29B70279C0"


def find_templates(runtime, target_type=BUTTON):
    import re
    targets = [target_type] if isinstance(target_type, str) else sorted(set(target_type))
    if not targets:
        return []
    encoded = [int(target, 16).to_bytes(8, "little") for target in targets]
    pattern = re.compile(b"|".join(re.escape(value) for value in encoded))
    matches = {}
    for chunk, patch, path in archives(runtime):
        family = matches.setdefault(chunk, {})
        with path.open("rb") as stream:
            removed, entries, length = read_table(stream, path, patch)
            for key, in struct.iter_unpack("<Q", removed):
                family.pop(key, None)
            info = stream.read(length)
            offset = 0
            for key, in struct.iter_unpack("<Q12x", entries):
                kind, span = struct.unpack_from("<4sI", info, offset)
                end = offset + 24 + span
                family.pop(key, None)
                if kind == b"PMET" and span >= 4:
                    count = struct.unpack_from("<I", info, offset+24)[0] & 0x3fffffff
                    if span != 4 + 9 * count:
                        raise ValueError(f"Unknown TEMP dependency format in {path.name}")
                    start = offset + 28 + count
                    match = pattern.search(info, start, end)
                    while match and (match.start()-start) % 8:
                        match = pattern.search(info, match.start()+1, end)
                    if match:
                        family[key] = path.name
                offset = end
            if len(info) != length or offset != length:
                raise ValueError(f"Incomplete resource descriptors in {path.name}")
    return sorted((f"{key:016X}", name) for family in matches.values() for key, name in family.items())


def load_asset(folder, metadata, key):
    template = json.loads((folder/(key+".TEMP.json")).read_bytes())
    deps = dependencies(metadata[key])
    graph = json.loads((folder/(deps[template["blueprintIndexInResourceHeader"]]+".TBLU.json")).read_bytes())
    nodes, parts = graph["subEntities"], template["subEntities"]
    if len(nodes) != len(parts) or any(n["logicalParent"] != p["logicalParent"] for n,p in zip(nodes,parts)):
        raise ValueError(f"Template and blueprint disagree for {key}")
    return graph, [deps[p["entityTypeResourceIndex"]] for p in parts], parts


def check_helpers(folder, metadata):
    def load(key):
        graph, types, _ = load_asset(folder,metadata,key)
        nodes = graph["subEntities"]
        def index(value):
            return next(i for i,n in enumerate(nodes) if n["entityId"] == int(value,16))
        def connected(table, source, output, target, entry):
            return any((e["fromID"],e["fromPinName"],e["toID"],e["toPinName"]) == (source,output,target,entry)
                       and e["constantPinValue"]["$type"] == "void" for e in graph[table])
        return graph["rootEntityIndex"], types, index, connected
    root, types, index, edge = load(BUTTON)
    helper, flag = index("96FD541208EEA1EE"), index("FEE8CBAC7177EBF1")
    assert types[helper] == PRESS and index("EF41B0BD1D370294") >= 0
    assert edge("pinConnections", helper, "Completed", flag, "SetTrue")
    assert edge("outputPinForwardings", helper, "Completed", root, "Completed")
    root, types, index, edge = load(PRESS)
    sub = index("B6DBA39A251BFEF1")
    assert types[sub] == SUB and edge("outputPinForwardings",sub,"Completed",root,"Completed")
    root, _, index, edge = load(SUB)
    native = index("8D3F75D05C8A615B")
    assert edge("outputPinForwardings",native,"Started",root,"Started")
    assert edge("outputPinForwardings",native,"Interrupted",root,"Interrupted")
    assert edge("pinConnections",native,"Executed",index("2F4A6D49DF55420A"),"Poll")
    assert edge("outputPinForwardings",index("2F4A6D49DF55420A"),"False",root,"Completed")
    assert edge("outputPinForwardings",index("D49B654EE1B5C527"),"Out06",root,"Completed")


def check(folder, inventory, output):
    metadata = {p.name[:16]:p for p in folder.rglob("*.TEMP.meta")}
    check_helpers(folder,metadata)
    rows = []
    for key, archive in inventory:
        g, types, parts = load_asset(folder,metadata,key)
        nodes = g["subEntities"]
        def local(v):
            i = v.get("entityIndex",-1)
            return i if v.get("externalSceneIndex",-1) == -1 and not v.get("exposedEntity") and 0<=i<len(nodes) else None
        controllers = {}
        for i,t in enumerate(types):
            if t != CONTROL: continue
            props = fields(parts[i])
            members = [local(v) for v in props.get("m_States",[])]
            if 2 <= len(members) <= 128 and len(set(members)) == len(members) and all(j is not None and types[j] in (PLAIN,CONDITIONAL) for j in members):
                for member in members: controllers.setdefault(member, []).append(i)
        if key == "009AAFAC5EA2ABC8":
            # Compare the active mission override against the named stock meeting.
            # Only read the entry edges of this particular controller.
            owner = next(i for i,node in enumerate(nodes) if node["entityId"] == 0x1A9728ED5E77BBA8)
            outcomes = {(nodes[e["fromID"]]["entityName"], nodes[e["toID"]]["entityName"])
                        for e in g["pinConnections"] if e["fromPinName"] == "OnDone"
                        and e["toPinName"] == "SetTrue" and e["constantPinValue"]["$type"] == "void"
                        and controllers.get(e["toID"]) == [owner]}
            assert {("HeroYuki_TalkBeforeMeeting", "InProgress"),
                    ("HeroYuki_TalkAtMeeting", "StandByRail"),
                    ("Yuki_StandByRail", "Done"), ("Yuki_GoToMeeting", "Failed")} <= outcomes
        for i,t in enumerate(types):
            if t != BUTTON: continue
            actor = local(fields(parts[i]).get("m_pActor",{}))
            targets = [e["toID"] for e in g["pinConnections"] if e["fromID"]==i and e["fromPinName"]=="Completed"
                       and e["toPinName"]=="SetTrue" and e["constantPinValue"]["$type"]=="void"
                       and e["toID"] in controllers]
            target = targets[0] if len(targets)==1 and len(controllers[targets[0]])==1 else None
            controller = controllers[target][0] if target is not None else None
            # External actor links and gated/nested controllers require runtime resolution.
            gate = fields(parts[controller]).get("m_rEnableCondition",{}) if controller is not None else {}
            root = not gate or (gate.get("externalSceneIndex",-1)==-1 and gate.get("entityIndex",-1)==-1 and not gate.get("exposedEntity"))
            status = "direct root and local actor" if actor is not None and target is not None and root else "requires additional binding"
            def ident(n):
                return "" if n is None else f"{nodes[n]['entityId']:016X}"
            rows.append((key,archive,ident(i),ident(actor),ident(controller),ident(target),nodes[target]["entityName"] if target is not None else "",status))
    with output.open("w",encoding="utf-8",newline="") as stream:
        writer=csv.writer(stream,delimiter="\t",lineterminator="\n")
        writer.writerow(("mission_template","active_archive","button","local_actor","controller","member","member_name","asset_result"))
        writer.writerows(rows)
    assert any(r[0]=="009AAFAC5EA2ABC8" and r[3]=="77EE84A3C29046B5" and r[4:7]==("1A9728ED5E77BBA8","7A57C831990F3891","TalkingBeforeMeeting") and r[-1]=="direct root and local actor" for r in rows)
    direct=[r for r in rows if r[-1]=="direct root and local actor"]
    print(f"PASS {len(inventory)} active templates inspected, {len(rows)} stock dialogue button placements, {len(direct)} direct root choice(s) with a local actor across {len(set(r[0] for r in direct))} template(s).")
    print("PASS Hokkaido meeting links the completed player talk prompt to TalkingBeforeMeeting. The two player conversations, the later NPC completion and the failure edge enter separate native phases.")
    print("Asset structure only. Native callbacks, route acceptance and movement on two PCs require playtests.")


if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("runtime", type=Path)
    sub=cli.add_subparsers(dest="command",required=True)
    sub.add_parser("list")
    audit=sub.add_parser("check")
    audit.add_argument("extracted",type=Path)
    audit.add_argument("output",type=Path)
    args=cli.parse_args()
    inventory=find_templates(args.runtime)
    if args.command=="list":
        for key,archive in inventory:print(key,archive,sep="\t")
    else:
        check(args.extracted,inventory,args.output)
