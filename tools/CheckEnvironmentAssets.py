"""Verify authored environment, door and item-spawner bindings used by the SDK adapter."""
import argparse
import json
from pathlib import Path


FIRE = "00CF5C1BD10C43E7"
HELPER = "00398A3D046FC377"
STORAGE = "00998DF697D29EBD"
ENTITIES = {
    HELPER: {0x50B8C8F323F42846: "Interaction_TurnOn", 0xD1B57683E18EAD24: "Interaction_TurnOff"},
    STORAGE: {0xA444BA01E138FC23: "BodyContainerNotEmpty", 0x795DB032C69BD2DF: "BodyContainerFull"},
    "008BABD81AFEC24A": {0x552D509FD9731D08: "SetPiece_Container_Action_EnterExit"},
    "00E9FF12BE38DE4C": {0x8B46973C63233CF0: "SetPiece_Container_Action_EnterExit"},
}
# A tuple identifies the specific source, output, destination and input.
CONNECTIONS = {
    FIRE: [
        (0xBB57A8C0F769522F, "OnFalse", 0x19C8B52EF6AD7B39, "Reset"),
        (0x4AFF8A075AD4AD2D, "OnTrue", 0xD5734B70CBD760C0, "Send"),
        (0x4AFF8A075AD4AD2D, "OnFalse", 0xD5734B70CBD760C0, "Stop"),
        (0x971307EDF6D2ADE2, "OnShot", 0xD5734B70CBD760C0, "Stop"),
        (0x414239CCCB0F3B43, "OnBroken", 0xD5734B70CBD760C0, "Stop"),
    ],
    STORAGE: [
        (0x082907B703B7EAB2, "ContainsVictim", 0x6AB45E6911B44F4C, "SetValue"),
        (0x082907B703B7EAB2, "ContainerFull", 0x314BBAA45FC1CD3D, "SetTrue"),
        (0x082907B703B7EAB2, "OnFlushBodyEnd", 0x314BBAA45FC1CD3D, "SetFalse"),
        (0x082907B703B7EAB2, "ContainerFull", 0x68DDC77227C912F4, "SetFalse"),
    ],
}


PLACED_NAMES = {
    "0002868917AFE6E0": {0xC1C614CBF7F19E57: "ItemSpawner_Driveway_Exit_Key"},
    "000F7CA5C9AC4EF4": {0xFB42476DD58EBAF8: "ItemSpawner_SpeedboatKey_01"},
    "00103D36DE9C2AC4": {0xFA0303F31D112779: "Hold for ticket showing", 0x8AA2D2E533015269: "miami_parking_ticket_a_01"},
}
PLACED_EDGES = {
    "00103D36DE9C2AC4": [
        (0x3B5E3ECF3547D7C6, "NestDestroyed", 0x34EAF008A446AC4A, "SpawnItem"),
        (0xD0E3B0FCC3455B39, "OnTrue", 0x5253E5D5920B6FF2, "SpawnItem"),
        (0xC5E71EF93DF69A7B, "OnHitmanEnter", 0x5F041796D92B18E, "SpawnItem"),
    ],
    "002E69256922F8F6": [
        (0xA7721A4D370A3CE7, "OnUnlock", 0xFE5B80617F62B714, "OpenDoorIn"),
        (0x8AD517AA73028D90, "OnUnlock", 0xE77870A7FA402D5E, "OpenDoorIn"),
        (0x24110D49C08662D7, "OnTrue", 0x3771D3C427C074B5, "OpenDoorOut"),
        (0xDA451CD287CFB555, "OnTrue", 0x2D2B8984EE7ABBF0, "CloseDoor"),
    ],
    "006DE61CDCE4C98D": [(0x5A5DFE5C837FB07E, "EventReceived", 0x7703BA81824579EB, "OpenDoorOut")],
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path)
    parser.add_argument("--placed", action="store_true", help="check the placed-item and door fixtures")
    args = parser.parse_args()
    roots = args.assets
    named, edges = (PLACED_NAMES, PLACED_EDGES) if args.placed else (ENTITIES, CONNECTIONS)
    failed = False
    print("resource\tcheck\tresult")
    for resource in sorted(named.keys() | edges.keys()):
        graph = json.loads((roots / (resource + ".TBLU.json")).read_text("utf-8-sig"))
        entities = graph["subEntities"]
        names = {node["entityId"]: node["entityName"] for node in entities}
        actual = {
            (entities[e["fromID"]]["entityId"], e["fromPinName"], entities[e["toID"]]["entityId"], e["toPinName"])
            for e in graph["pinConnections"]
            if 0 <= e["fromID"] < len(entities) and 0 <= e["toID"] < len(entities)
        }
        checks = [(name, names.get(key) == name) for key, name in named.get(resource, {}).items()]
        checks.extend((f"{a:016X}.{out} -> {b:016X}.{pin}", (a, out, b, pin) in actual)
                      for a, out, b, pin in edges.get(resource, []))
        for label, found in checks:
            print(resource, label, "present" if found else "missing", sep="\t")
            failed |= not found
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
