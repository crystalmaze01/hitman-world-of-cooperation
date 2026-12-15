"""Identify the public state and accepted action pins in installed act templates."""
import argparse
import csv
import json
import sys
from pathlib import Path

sys.path.insert(0,str(Path(__file__).resolve().parent))
from CheckStoryAssets import dependencies


def public_contract(graph,types):
    root=graph["rootEntityIndex"]
    alias=graph["subEntities"][root]["propertyAliases"]
    state=[a["entityID"] for a in alias if a["sAliasName"]=="m_eState" and a["sPropertyName"]=="m_eState"]
    starts=[p for p in graph["inputPinForwardings"] if p["fromID"]==root and p["fromPinName"]=="Start" and
            p["constantPinValue"]["$type"]=="void"]
    outputs=sorted({p["toPinName"] for p in graph["outputPinForwardings"] if p["toID"]==root and
                    p["constantPinValue"]["$type"]=="void"})
    state_source=types[state[0]] if len(state)==1 and 0<=state[0]<len(types) else ""
    return state_source,len(starts),outputs


def audit(assets,destination,extra=()):
    rows = {}
    for folder in (assets, *extra):
        for line in (folder/"variants.tsv").read_text().splitlines():
            key,archive,bp,blueprint_archive=line.split("\t")
            factory=folder/Path(archive).stem
            blue=folder/Path(blueprint_archive).stem
            meta,=factory.rglob(key+".TEMP.meta")
            deps=dependencies(meta)
            template=json.loads((factory/(key+".TEMP.json")).read_bytes())
            if deps[template["blueprintIndexInResourceHeader"]]!=bp:
                raise ValueError(f"{key}: referenced blueprint differs")
            graph=json.loads((blue/(bp+".TBLU.json")).read_bytes())
            parts=template["subEntities"]
            if [p["logicalParent"] for p in parts]!=[n["logicalParent"] for n in graph["subEntities"]]:
                raise ValueError(f"{key}: incompatible template and blueprint pair in {archive}, {blueprint_archive}")
            source,starts,outputs=public_contract(graph,[deps[p["entityTypeResourceIndex"]] for p in parts])
            identity = (key, archive, bp, blueprint_archive)
            value = (source, starts, "|".join(outputs))
            if identity in rows and rows[identity] != value:
                raise ValueError(f"{key}: conflicting interface for the same mounted pair")
            rows[identity] = value
    rows = [(*key, *value) for key, value in sorted(rows.items())]
    with destination.open("w",encoding="utf-8",newline="") as stream:
        writer=csv.writer(stream,delimiter="\t",lineterminator="\n")
        writer.writerow(("act_template","archive","blueprint","blueprint_archive","state_alias_factory","start_forwardings","public_outputs"))
        writer.writerows(rows)
    print(f"{sum(bool(r[4]) and r[5]>0 for r in rows)} of {len(rows)} act template/blueprint pairs expose a unique m_eState alias and forward Start")


if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("assets",type=Path);cli.add_argument("output",type=Path)
    cli.add_argument("--extra", type=Path, action="append", default=[])
    args=cli.parse_args()
    audit(args.assets,args.output,args.extra)
