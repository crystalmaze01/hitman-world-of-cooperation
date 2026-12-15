"""Resolve screenplay actions through their native children and gate item fallbacks."""
import argparse
import csv
import json
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory

sys.path.insert(0,str(Path(__file__).resolve().parent))
from BuildApproachConditions import BASIC, POLL
from BuildProfessionRoutes import emit_patch, identifier
from zlib import crc32
from CheckStoryAssets import dependencies

BEHAVIOR="00DBE029A2634978"
NATIVE="002E44302D9B5617"
MODE="WOCFallbackMode"
# QuickEntity decodes custom property IDs as unsigned decimal strings. The
# blueprint alias keeps the readable name; instance overrides use its CRC.
MODE_ID=str(crc32(MODE.encode("ascii")))
REQUEST="WOCFallbackRequested"
APPLY="WOCStartFallback"


def shape(graph,types,readable):
    nodes=graph["subEntities"]
    root=graph["rootEntityIndex"]
    starts=[p for p in graph["inputPinForwardings"] if p["fromID"]==root and p["fromPinName"]=="Start"]
    if len(starts)!=1:return None
    start=starts[0];primary=start["toID"]
    def direct(p,a,b):
        return p["fromPinName"]==a and p["toPinName"]==b and p["constantPinValue"]["$type"]=="void"
    if not 0<=primary<len(types) or not direct(start,"Start","Start") or types[primary] not in readable:return None
    outputs=[p for p in graph["outputPinForwardings"] if p["toID"]==root]
    def sources(name):
        pins=[p for p in outputs if p["toPinName"]==name]
        return sorted(p["fromID"] for p in pins) if all(direct(p,name,name) for p in pins) else []
    actors=sorted(a["entityID"] for a in nodes[root]["propertyAliases"] if a["sAliasName"]=="m_pActor" and a["sPropertyName"]=="m_pActor")
    if actors!=sources("OnStart") or actors!=sources("OnActTimeout") or primary not in actors:return None
    if actors==[primary]:
        return (primary,None) if types[primary]==BEHAVIOR else None
    if len(actors)!=2 or len(set(actors))!=2 or sources("OnNoItem")!=[primary]:return None
    fallback=next(i for i in actors if i!=primary)
    if not 0<=fallback<len(types) or types[fallback] not in readable:return None
    inputs=[p for table in ("pinConnections","inputPinForwardings") for p in graph[table] if p["toID"]==fallback and p["toPinName"]=="Start"]
    if len(inputs)!=1 or inputs[0]["fromID"]!=primary or not direct(inputs[0],"OnNoItem","Start"):return None
    return primary,fallback


def patch_wrapper(key,root,primary,fallback,mode,poll):
    def edit(entities):
        r=entities[root]
        if mode in entities or poll in entities or MODE in r.get("propertyAliases",{}) or APPLY in r.get("inputCopying",{}):
            raise ValueError(f"{key}: helper collision")
        pins=entities[primary]["events"]["OnNoItem"]
        # The internal fallback originally runs inside the wrapper. Keep this
        # exact position on the native source, including for stock solo play.
        if pins!={"Start":[fallback]}:raise ValueError(f"{key}: extra fallbacks on primary")
        entities[primary]["events"]["OnNoItem"]={"Poll":[poll]}
        entities[mode]=dict(parent=root,name="WOC local fallback",factory=BASIC+"entitytype",blueprint=BASIC+"entityblueprint",
                            properties={"m_bValue":{"type":"bool","value":True}})
        entities[poll]=dict(parent=root,name="WOC choose fallback",factory=POLL+"entitytype",blueprint=POLL+"entityblueprint",
                            properties={"m_rValueEntity":{"type":"SEntityTemplateReference","value":mode}},
                            events={"PollTrue":{"Start":[fallback]}},outputCopying={"PollFalse":{REQUEST:[root]}})
        r.setdefault("propertyAliases",{})[MODE]=[dict(originalProperty="m_rValueEntity",originalEntity=poll)]
        r.setdefault("inputCopying",{})[APPLY]={"Start":[fallback]}
        def verify(decoded):
            assert decoded[primary]["events"]["OnNoItem"]=={"Poll":[poll]}
            assert decoded[poll]["events"]==entities[poll]["events"] and decoded[poll]["outputCopying"]==entities[poll]["outputCopying"]
            assert decoded[poll]["properties"]["m_rValueEntity"]["value"]==mode and decoded[mode]["properties"]["m_bValue"]["value"] is True
            assert decoded[root]["propertyAliases"][MODE]==r["propertyAliases"][MODE] and decoded[root]["inputCopying"][APPLY]==r["inputCopying"][APPLY]
        return verify
    return edit


def build(variants,contracts,children,tools,output,table):
    def rows(path):
        with path.open(encoding="utf-8",newline="") as stream:return list(csv.DictReader(stream,delimiter="\t"))
    def valid(row):
        return row["start_forwardings"]=="1" and (row["state_alias_factory"]==BEHAVIOR or
               (row["act_template"]==BEHAVIOR and row["state_alias_factory"]==NATIVE))
    child_rows=rows(children)
    readable={r["act_template"] for r in child_rows if all(valid(v) for v in child_rows if v["act_template"]==r["act_template"])}
    contracts=rows(contracts)
    unknown={r["act_template"] for r in contracts if not valid(r)}
    entries={}
    families={}
    for row in contracts:
        key=row["act_template"]
        if key not in unknown:continue
        archive=row["archive"];bf=variants/Path(row["blueprint_archive"]).stem;tf=variants/Path(archive).stem
        bp=row["blueprint"]
        tm,=tf.rglob(key+".TEMP.meta");bm,=bf.rglob(bp+".TBLU.meta")
        tj=tf/(key+".TEMP.json");bj=bf/(bp+".TBLU.json")
        t=json.loads(tj.read_bytes());g=json.loads(bj.read_bytes());d=dependencies(tm)
        if d[t["blueprintIndexInResourceHeader"]]!=bp or [x["logicalParent"] for x in t["subEntities"]]!=[n["logicalParent"] for n in g["subEntities"]]:
            raise ValueError(f"{key}: incompatible factory and blueprint")
        choice=shape(g,[d[p["entityTypeResourceIndex"]] for p in t["subEntities"]],readable)
        if not choice:raise ValueError(f"{key}: unresolved nested action interface")
        primary,fallback=choice
        def ident(i):return f"{g['subEntities'][i]['entityId']:016x}"
        root=ident(g["rootEntityIndex"])
        mode,poll=(identifier(key,root,"nested "+name) for name in ("local","poll"))
        spec=(ident(primary),ident(fallback) if fallback is not None else "",poll if fallback is not None else "")
        if entries.setdefault(key,spec)!=spec:raise ValueError(f"{key}: nested IDs vary across mounts")
        if fallback is None:continue
        with TemporaryDirectory() as name:
            folder=Path(name)
            for path in (tm,bm,tj,bj):shutil.copyfile(path,folder/path.name)
            emit_patch(folder,{key:folder/tm.name},tools,output,key,archive,{},
                       edit_entities=patch_wrapper(key,root,spec[0],spec[1],mode,poll))
            chunk=archive.split("patch")[0].split(".")[0]
            patch=output/"content"/chunk/(key+".entity.patch.json")
            if families.setdefault(key,patch.read_bytes())!=patch.read_bytes():raise ValueError(f"{key}: mount-specific patch differs")
    with table.open("w",encoding="utf-8",newline="") as stream:
        writer=csv.writer(stream,delimiter="\t",lineterminator="\n")
        writer.writerow(("act_template","primary_child","fallback_child","fallback_poll"))
        writer.writerows((k,*v) for k,v in sorted(entries.items()))
    print(f"PASS {len(entries)} composite act contracts, {len(families)} item fallback factories",flush=True)


if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    for name in ("variants","contracts","children","tools","output","table"):cli.add_argument(name,type=Path)
    build(*(p.resolve() for p in vars(cli.parse_args()).values()))
