"""Trace stock give-item availability and persistent hand-in results in installed game graphs."""
import argparse
import csv
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from CheckStoryAssets import dependencies
from CheckStoryTerminals import fields


GIVE = "003CBBEAB1E01A3D"
AVAILABILITY = 0xACDF495297462231
ROOT = 0x176901F6E40C1022
BASIC = "0095977AC112DAE8"
SETTER = "001A62A6AE189992"


def selection_path(directory, meta, output):
    """Follow the authored required-item aliases down to the actual native subaction."""
    key = GIVE
    visited = set()
    rows = []
    while key in meta and key not in visited:
        visited.add(key)
        template = json.loads((directory / (key + ".TEMP.json")).read_bytes())
        deps = dependencies(meta[key])
        blueprint = deps[template["blueprintIndexInResourceHeader"]]
        graph = json.loads((directory / (blueprint + ".TBLU.json")).read_bytes())
        root = graph["rootEntityIndex"]
        nodes = graph["subEntities"]
        aliases = [a for a in nodes[root]["propertyAliases"]
                   if a["sAliasName"] == "m_RequiredItem" and a["sPropertyName"] == "m_RequiredItem"]
        if len(aliases) != 1:
            raise ValueError(f"{key}: required physical item has no unique alias")
        child = aliases[0]["entityID"]
        part = template["subEntities"][child]
        child_type = deps[part["entityTypeResourceIndex"]]
        if key == GIVE:
            pins = [p for p in graph["pinConnections"] if p["fromID"] == child and
                    p["fromPinName"] == "ItemUsed" and p["toPinName"] == "SetItem"]
            destinations = {nodes[p["toID"]]["entityName"] for p in pins}
            if destinations != {"HeroItemAction", "ActorItemAction"}:
                raise ValueError("stock give does not select both inventory action inputs")
        else:
            pins = [p for p in graph["outputPinForwardings"] if
                    p["fromID"] == child and p["toID"] == root and
                    p["fromPinName"] == p["toPinName"] == "ItemUsed"]
            if len(pins) != 1:
                raise ValueError(f"{key}: physical selection is not forwarded")
        if any(p.get("constantPinValue", {}).get("$type") != "void" for p in pins):
            raise ValueError(f"{key}: selection payload is replaced")
        rows.append((key, f"{nodes[child]['entityId']:016X}", child_type, len(pins)))
        key = child_type
    if key != "008B992E1BAEF6AC":
        raise ValueError(f"selection ends at unknown native type {key}")
    with output.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream, delimiter="\t", lineterminator="\n")
        writer.writerow(("template", "required_item_alias_child", "child_type", "selection_edges"))
        writer.writerows(rows)


def response_evidence(key, nodes, parts, types, edges, forwards):
    """Emit the subset used by the production topology matcher. No game text or resources."""
    if not any(e["fromPinName"]=="ItemGiven" and e["toPinName"]=="Start" for e in edges):
        return []
    rows=[f"graph {key}"]
    aliases={}
    def token(name):
        if name in {"ItemGiven","ShownInvitation","OnDone","OnTrue"}:
            return name
        return aliases.setdefault(name, "alias"+str(len(aliases)))
    def local(index,prop,expected):
        ref=fields(parts[index]).get(prop,{})
        n=ref.get("entityIndex",-1)
        if (ref.get("externalSceneIndex")==-1 and not ref.get("exposedEntity") and
                0<=n<len(parts) and types[n]==expected):
            return n
        return -1
    for e in forwards:
        a,b=e["fromID"],e["toID"]
        if min(a,b)<0 or max(a,b)>=len(parts) or not e["toPinName"]:
            continue
        plain=int(e.get("constantPinValue",{}).get("$type","void")=="void")
        rows.append(f"forward {a} {b} {token(e['fromPinName'])} {token(e['toPinName'])} {plain}")
    for e in edges:
        a,b=e["fromID"],e["toID"]
        output,target=e["fromPinName"],e["toPinName"]
        if min(a,b)<0 or max(a,b)>=len(parts) or target not in {"Start","Done","SetTrue","Toggle","SetFalse","SetValue"}:
            continue
        plain=int(e.get("constantPinValue",{}).get("$type","void")=="void")
        kind=token(output)
        if target=="Done" and kind=="OnDone" and types[b]=="000C288A323918F9":
            original=local(b,"m_rOriginalDrama","005B2A6454B76874")
            if original>=0:
                rows.append(f"proxy {b} {original}")
        if target=="SetTrue" and (types[b]==BASIC or (types[b]==SETTER and local(b,"m_rValueEntity",BASIC)>=0)):
            rows.append(f"bool {b}")
        rows.append(f"pin {a} {b} {kind} {target} {plain}")
        if kind=="ItemGiven" and types[a]==GIVE:
            rows.append(f"give {a}")
        if target!="Done" or kind!="OnTrue" or types[a]!="00E4CD1E45EC6491":
            continue
        props=fields(parts[a])
        pair=props.get("m_aValues",[])
        if len(pair)!=2 or "m_eEvaluation" in props:
            continue
        if not all(p.get("externalSceneIndex")==-1 and not p.get("exposedEntity") and
                   0<=p.get("entityIndex",-1)<len(parts) and types[p["entityIndex"]]==BASIC for p in pair):
            continue
        x,y=(p["entityIndex"] for p in pair)
        if x!=y:
            rows.append(f"join {a} {x} {y}")
    return rows


def main(directory, contracts=None, selection=None, responses=None):
    meta = {p.name[:16]: p for p in directory.rglob("*.TEMP.meta")}
    if selection is not None:
        selection_path(directory, meta, selection)
    stock = False
    rows = []
    contract_rows = []
    response_rows = []
    for key, path in sorted(meta.items()):
        template = directory / (key + ".TEMP.json")
        if not template.exists():
            continue
        data = json.loads(template.read_bytes())
        deps = dependencies(path)
        blue = directory / (deps[data["blueprintIndexInResourceHeader"]] + ".TBLU.json")
        if not blue.exists():
            continue
        graph = json.loads(blue.read_bytes())
        nodes, parts = graph["subEntities"], data["subEntities"]
        if len(nodes) != len(parts):
            raise ValueError(f"{key} template and blueprint disagree")
        types = [deps[p["entityTypeResourceIndex"]] for p in parts]
        edges = graph["pinConnections"]
        if responses is not None:
            response_rows.extend(response_evidence(key, nodes, parts, types, edges, graph.get("outputPinForwardings",[])))
        if key == GIVE:
            ids = [node["entityId"] for node in nodes]
            gate = ids.index(AVAILABILITY)
            def connects(edges, a, pin, b, target):
                return any(e["fromID"] == a and e["fromPinName"] == pin and
                           e["toID"] == b and e["toPinName"] == target for e in edges)
            helper = ids.index(0x996B9A0ECC3397AE)
            fork = ids.index(0x02288C5D98036E3E)
            consume = ids.index(0x6C410044EF6FD2CA)
            condition = fields(parts[ids.index(0x49742440B6DCFA53)])
            stock = (fields(parts[gate]).get("m_bValue") is True and
                     any(r["entityIndex"] == gate for r in condition["m_aValues"]) and
                     connects(edges, helper, "OnInteractionAnimEvent", gate, "SetFalse") and
                     connects(graph["inputPinForwardings"], ids.index(ROOT), "ItemReset", gate, "SetTrue") and
                     connects(edges, helper, "ItemUsed", consume, "SetItem") and
                     connects(edges, helper, "Completed", fork, "In") and
                     connects(edges, fork, "Out01", consume, "ConsumeFromInventory"))
        def leaf(i):
            if types[i] == BASIC:
                return i
            if types[i] == SETTER:
                target = fields(parts[i]).get("m_rValueEntity", {})
                n = target.get("entityIndex", -1)
                if target.get("externalSceneIndex") == -1 and 0 <= n < len(parts) and types[n] == BASIC:
                    return n
            return None
        resets = set()
        for edge in edges:
            if edge["toID"] >= 0 and edge["toPinName"] in ("Toggle", "SetFalse", "SetValue"):
                resets.add(leaf(edge["toID"]))
        for edge in edges:
            a, b = edge["fromID"], edge["toID"]
            if (a >= 0 and b >= 0 and types[a] == GIVE and types[b] == "00FDF454C47B24EB"
                    and edge["fromPinName"] == "ItemGiven" and edge["toPinName"] == "Trigger"
                    and edge.get("constantPinValue", {}).get("$type", "void") == "void"):
                name = fields(parts[b]).get("m_sName")
                if name:
                    token = fields(parts[a]).get("m_RequiredItem", {})
                    idx = token.get("entityIndex", -1)
                    required = (f"{nodes[idx]['entityId']:016X}" if token.get("externalSceneIndex")==-1
                                and 0 <= idx < len(nodes) else "")
                    contract_rows.append((key, f"{nodes[a]['entityId']:016X}", "ItemGiven",
                                          f"{nodes[b]['entityId']:016X}", required, name))
            if a < 0 or b < 0 or edge["toPinName"] != "SetTrue":
                continue
            pin = edge["fromPinName"]
            if pin not in ("ItemGiven", "ShownInvitation"):
                continue
            target = leaf(b)
            if target is None:
                continue
            rows.append((key, f"{nodes[a]['entityId']:016X}", pin, f"{nodes[b]['entityId']:016X}",
                         f"{nodes[target]['entityId']:016X}", "resettable" if target in resets else "positive"))
    print("template\tsource\toutput\twriter\tobserved_boolean\tlocal_graph")
    for row in rows:
        print(*row, sep="\t")
    if contracts is not None:
        with contracts.open("w", encoding="utf-8", newline="") as out:
            writer = csv.writer(out, delimiter="\t", lineterminator="\n")
            writer.writerow(("template","source","output","contract_target","required_item","native_event"))
            writer.writerows(contract_rows)
    if responses is not None:
        responses.write_text("\n".join(response_rows)+"\n", encoding="ascii")
    if not stock:
        raise ValueError("stock acceptance, reset, inventory consumption or required condition edge missing")
    if not rows:
        raise ValueError("no locally resolvable hand-in results found")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path)
    parser.add_argument("--contracts", type=Path, help="Output TSV for typed native hand-in events")
    parser.add_argument("--selection", type=Path, help="Trace physical selection to the native subaction")
    parser.add_argument("--responses", type=Path, help="Local pin indices for CheckRecipientGraph.cpp")
    args = parser.parse_args()
    main(args.assets, args.contracts, args.selection, args.responses)
