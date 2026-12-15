"""Inspect stock actor variation presets eligible for replay with their owning action."""
import argparse
import csv
import json
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from CheckStoryAssets import dependencies

NATIVE_SETTER = "009AEED38C2C1F4D"  # ZSetAnimVariation
ENTITY = "0031B66C16E8815D"


def pure_preset(g, types):
    root = g["rootEntityIndex"]
    if types[root] != ENTITY or any(g.get(k) for k in (
            "pinConnections", "outputPinForwardings", "pinConnectionOverrides",
            "pinConnectionOverrideDeletes", "overrideDeletes")):
        return False
    aliases = [a for a in g["subEntities"][root]["propertyAliases"] if a["sAliasName"] == "m_rActor"]
    if len(aliases) != 1 or aliases[0]["sPropertyName"] != "m_rActor":
        return False
    child = aliases[0]["entityID"]
    if not 0 <= child < len(types) or types[child] != NATIVE_SETTER:
        return False
    actual = [(e["fromID"], e["fromPinName"], e["toID"], e["toPinName"], e["constantPinValue"]["$type"])
              for e in g["inputPinForwardings"]]
    return sorted(actual) == sorted((root, p, child, p, "void") for p in ("Set", "SetIActor"))


def audit(folder, destination):
    rows = []
    for line in (folder / "variants.tsv").read_text().splitlines():
        key, archive, bp, mount = line.split()
        loc = folder / Path(archive).stem
        meta, = loc.rglob(key + ".TEMP.meta")
        deps = dependencies(meta)
        temp = json.loads((loc / (key + ".TEMP.json")).read_bytes())
        graph = json.loads((folder / Path(mount).stem / (bp + ".TBLU.json")).read_bytes())
        parts = temp["subEntities"]
        if deps[temp["blueprintIndexInResourceHeader"]] != bp or (
                [n["logicalParent"] for n in graph["subEntities"]] != [p["logicalParent"] for p in parts]):
            raise ValueError(f"{key}: mismatched actor variation template and blueprint")
        rows.append((key, archive, bp, mount, int(pure_preset(graph, [deps[p["entityTypeResourceIndex"]] for p in parts]))))
    with destination.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream, delimiter="\t", lineterminator="\n")
        writer.writerow(("preset", "archive", "blueprint", "blueprint_archive", "pure_set"))
        writer.writerows(sorted(rows))
    print(f"{sum(r[-1] for r in rows)} of {len(rows)} mounted variation presets forward Set to the bound native actor")


def presets():
    with (Path(__file__).resolve().parents[1] / "validation/actor-variation-setters.tsv").open(encoding="utf-8") as f:
        rows = list(csv.DictReader(f, delimiter="\t"))
    return {r["preset"] for r in rows} - {r["preset"] for r in rows if r["pure_set"] != "1"}


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("assets", type=Path)
    cli.add_argument("output", type=Path)
    args = cli.parse_args()
    audit(args.assets, args.output)
