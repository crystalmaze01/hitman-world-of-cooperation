"""Trace dialogue edges through stock State_Set wrappers and their enabling conditions."""
import argparse
import csv
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from CheckTalkPrompts import BUTTON, find_templates, load_asset
from CheckStoryRoutes import CONTROL
from CheckStoryTerminals import fields

SETTER = "007A1C7B4863E67C"


def local(ref, size):
    if not isinstance(ref, dict):
        return None
    index = ref.get("entityIndex", -1)
    if ref.get("externalSceneIndex") == -1 and not ref.get("exposedEntity") and 0 <= index < size:
        return index
    return None


def inspect(runtime, folder, output):
    meta = {p.name[:16]: p for p in folder.rglob("*.TEMP.meta")}
    graph, _, _ = load_asset(folder, meta, SETTER)
    nodes = graph["subEntities"]
    root = graph["rootEntityIndex"]
    proxy = next(i for i, n in enumerate(nodes) if n["entityId"] == 0xD6ED03FEB3794C79)
    assert {"entityID": proxy, "sAliasName": "m_rState", "sPropertyName": "m_rState"} in nodes[root]["propertyAliases"]
    assert any((e["fromID"], e["toID"], e["fromPinName"], e["toPinName"], e["constantPinValue"]["$type"]) ==
               (root, proxy, "SetTrue", "SetCurrent", "void") for e in graph["inputPinForwardings"])

    results = []
    for template, archive in find_templates(runtime):
        graph, types, parts = load_asset(folder, meta, template)
        nodes = graph["subEntities"]
        def label(index):
            return nodes[index]["entityName"] if index is not None else ""
        def ident(index):
            return f"{nodes[index]['entityId']:016X}" if index is not None else ""
        owners = {}
        for i, kind in enumerate(types):
            if kind == CONTROL:
                for value in fields(parts[i]).get("m_States", []):
                    member = local(value, len(nodes))
                    if member is not None:
                        owners.setdefault(member, set()).add(i)
        for e in graph["pinConnections"]:
            button, setter = e["fromID"], e["toID"]
            if not (0 <= button < len(nodes) and 0 <= setter < len(nodes)):
                continue
            if (types[button], types[setter], e["toPinName"], e["constantPinValue"]["$type"]) != (BUTTON, SETTER, "SetTrue", "void"):
                continue
            actor = local(fields(parts[button]).get("m_pActor", {}), len(nodes))
            member = local(fields(parts[setter]).get("m_rState", {}), len(nodes))
            controllers = owners.get(member, set())
            controller = next(iter(controllers)) if len(controllers) == 1 else None
            gate = local(fields(parts[controller]).get("m_rEnableCondition", {}), len(nodes)) if controller is not None else None
            conditions = [local(v, len(nodes)) for v in fields(parts[gate]).get("m_aValues", [])] if gate is not None else []
            requirements = [local(fields(parts[c]).get("m_rRequirements", {}), len(nodes))
                            for c in conditions if c is not None]
            results.append((template, archive, ident(button), e["fromPinName"], ident(actor), ident(setter), ident(member),
                            label(member), ident(controller), ident(gate), label(gate), ",".join(map(label, conditions)),
                            ",".join(map(label, requirements))))
    assert any(r[0] == "006026A87FB981F5" and r[3] == "Started" and r[6] == "612094AAF5B5F0BF" and
               r[8:11] == ("D1B2010E304E7168", "7E999C13B48A0BB5", "EC_HMAsBodyguard") and
               r[-2:] == ("HMDisguisedAsBodyguard", "Prof_Sapienza_Guard_BodyGuard") for r in results)
    with output.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream, delimiter="\t", lineterminator="\n")
        writer.writerow(("mission_template", "archive", "button", "output", "actor", "setter", "member",
                         "member_name", "controller", "enable_gate", "gate_name", "condition_names", "requirements"))
        writer.writerows(results)
    print(f"PASS {len(results)} stock dialogue-to-State_Set edges in active templates.")
    print("Sapienza lawyer escort requires the bodyguard outfit predicate. The button changes the escort state on Started.")
    print("This audit verifies the native reference and condition graph. Multiplayer permission and navigation require separate checks.")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("runtime", type=Path)
    cli.add_argument("assets", type=Path)
    cli.add_argument("output", type=Path)
    args = cli.parse_args()
    inspect(args.runtime, args.assets, args.output)
