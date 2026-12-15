"""Locate stock AI approach paths whose arrival clears a route request in an authored drama."""
import argparse
import csv
from pathlib import Path
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
from BuildProfessionRoutes import CONTROL, DRAMA, fields, find_templates, inventory, load_asset, local

DISTANCE = "0099CFA2CBEF8997"
SET_BOOL = "001A62A6AE189992"
OPERATION = "00E4CD1E45EC6491"
STATE_GET = "00D6170E9D8C3F69"
SPATIAL = "00A0A2026E9090BC"


def approaches(g, types, parts):
    nodes = g["subEntities"]
    data = [fields(p) for p in parts]
    def links(i, name):
        value = data[i].get(name,[])
        return [local(x,len(nodes)) for x in (value if isinstance(value,list) else [value])]
    def edges(table):
        return [(p["fromID"],p["fromPinName"],p["toID"],p["toPinName"]) for p in g[table]
                if p["constantPinValue"]["$type"]=="void"]
    members = {member for i,t in enumerate(types) if t==CONTROL for member in links(i,"m_States") if member is not None}
    signals = edges("pinConnections")
    for result, rising, drama, output in edges("outputPinForwardings"):
        if types[result]!=OPERATION or rising!="OnTrue" or types[drama]!=DRAMA:
            continue
        required=links(result,"m_aValues")
        if len(required)!=1 or required[0] is None or types[required[0]]!=DISTANCE:
            continue
        condition=required[0]
        if data[result].get("m_eEvaluation","ALL") not in {"ALL","ANY"}:
            continue
        acts=links(condition,"m_rActBehavior")
        if len(acts)!=1 or acts[0] is None:
            continue
        act=acts[0]
        path=links(act,"m_aApproachPath")
        if not path or any(p is None or types[p]!=SPATIAL for p in path):
            continue
        gates=links(drama,"m_EnableConditions")
        if len(gates)!=1 or gates[0] is None or types[gates[0]]!=STATE_GET:
            continue
        state=links(gates[0],"m_rState")
        if len(state)!=1 or state[0] not in members:
            continue
        roles=links(act,"m_pActor")
        if len(roles)!=1 or roles[0] is None:
            continue
        actors=links(roles[0],"m_aActors")
        if len(actors)!=1 or actors[0] is None:
            continue
        for src,pin,target,operation in signals:
            if (src,pin,operation)!=(drama,output,"SetFalse") or types[target]!=SET_BOOL:
                continue
            flags=links(target,"m_aValueEntities")
            if len(flags)==1 and flags[0] is not None:
                yield [nodes[i]["entityId"] for i in (drama,state[0],actors[0],act,condition,flags[0])], path, data[condition]


def main(folder, output, runtime=None):
    rows=[]
    meta={p.name[:16]:p for p in folder.rglob("*.TEMP.meta")}
    candidates=inventory(folder,"candidates.tsv")
    if runtime:
        expected=set.intersection(*(set(find_templates(runtime,k)) for k in (DISTANCE,DRAMA,CONTROL)))
        assert expected==set(map(tuple,candidates))
    for key,archive in candidates:
        for nodes, path, rule in approaches(*load_asset(folder,meta,key)):
            rows.append((key,archive,*(f"{i:016X}" for i in nodes),len(path),
                         rule.get("m_fConditionValidDistance"),rule.get("m_bUseDistanceOnPath")))
    with output.open("w",encoding="utf-8",newline="") as stream:
        writer=csv.writer(stream,delimiter="\t",lineterminator="\n")
        writer.writerow(("mission_template","archive","drama","state","actor","act","arrival","request",
                         "waypoints","explicit_radius","explicit_path_distance"))
        writer.writerows(rows)
    print(f"Matched {len(rows)} stock arrival-to-request-reset paths in {len(set(r[0] for r in rows))} templates "
          f"across {len(candidates)} active candidates. This is asset coverage.")


if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("assets",type=Path)
    cli.add_argument("output",type=Path)
    cli.add_argument("--runtime",type=Path)
    args=cli.parse_args()
    main(args.assets,args.output,args.runtime)
