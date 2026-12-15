"""Instrument native Set selections for locally bound actors in the installed graphs."""
import argparse
import csv
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import shutil
import sys
import tempfile
sys.path.insert(0, str(Path(__file__).resolve().parent))
from ActorVariationAssets import placed, variants
from BuildActPhases import BASIC, ENTITY, POLL
from BuildProfessionRoutes import emit_patch, identifier
from CheckVariationSetters import NATIVE_SETTER, pure_preset


def groups(graph, types, parts, factories, mixed):
    nodes = graph["subEntities"]
    blocked = set()
    sets = defaultdict(dict)
    aliases={a["entityID"] for n in nodes for a in n["propertyAliases"] if a["sPropertyName"]=="m_rActor"}
    for i, actor, _, edges, retarget in placed(graph, types, parts, factories | mixed):
        if actor is None:
            continue
        if types[i] in mixed or retarget or i == graph["rootEntityIndex"]:
            blocked.add(actor)
            continue
        if not edges:
            # There is no authored input to interpose at this site.
            blocked.add(actor)
            continue
        if any(e["constantPinValue"]["$type"] != "void" or not 0 <= e["fromID"] < len(nodes) for _,e in edges):
            blocked.add(actor)
            continue
        if i in aliases:
            blocked.add(actor)
            continue
        sets[actor][i] = edges
    return {actor:writers for actor,writers in sets.items() if actor not in blocked}


def editor(key, graph, selected, bindings):
    ids = [f"{n['entityId']:016x}" for n in graph["subEntities"]]
    root = ids[graph["rootEntityIndex"]]
    def apply(entities):
        added, touched = {}, set()
        def add(ident, parent, typ, title, **props):
            if ident in entities: raise ValueError(f"{key}: helper ID collision")
            entities[ident] = added[ident] = dict(parent=parent,name="WOC actor variation "+title,
                factory=typ+"entitytype",blueprint=typ+"entityblueprint",**props)
        def flag(ident, parent, value):
            add(ident,parent,BASIC,"state",properties={"m_bValue":{"type":"bool","value":value}})
        for actor, writers in selected.items():
            ident = lambda *fields: identifier(key,ids[actor],"variation",*fields)
            mode = ident("native")
            flag(mode,root,True)
            marks = {i:ident(ids[i],"selected") for i in writers}
            for i, edges in writers.items():
                target = ids[i]
                mark = marks[i]
                relay = ident(target,"apply")
                poll = ident(target,"authority")
                flag(mark,mode,False)
                apply = {"Set":[target],"SetTrue":[mark]}
                others = [m for m in marks.values() if m != mark]
                if others: apply["SetFalse"] = others
                add(relay,mode,ENTITY,"selection",inputCopying={"Set":{"Poll":[poll]},"WOCApply":apply})
                add(poll,mode,POLL,"authority",properties={"m_rValueEntity":{"type":"SEntityTemplateReference","value":mode}},
                    events={"PollTrue":{"WOCApply":[relay]}})
                for table, edge in edges:
                    src = ids[edge["fromID"]]
                    field = "events" if table == "pinConnections" else "inputCopying"
                    pin = edge["fromPinName"]
                    dests = entities[src][field][pin]["Set"]
                    if dests.count(target)!=1: raise ValueError(f"{key}: ambiguous input into {target}")
                    dests[dests.index(target)] = relay
                    touched.add((src,field,pin))
                bindings.append((root,mode,ids[actor],target,mark,poll,relay))
        # A QuickEntity delta can append a changed target behind an unchanged
        # sibling. Move the entire ordered Set fanout into one forwarding input;
        # the source keeps a single replacement at the original call site.
        for src,field,pin in sorted(touched):
            dests=entities[src][field][pin]["Set"]
            if len(dests)>1:
                bus=identifier(key,src,field,pin,"variation ordered Set")
                add(bus,root,ENTITY,"ordered Set",inputCopying={"Set":{"Set":dests.copy()}})
                dests[:]=[bus]
        def verify(decoded):
            for ident, expected in added.items():
                for field in ("events","inputCopying","properties"):
                    if decoded[ident].get(field,{}) != expected.get(field,{}): raise ValueError((key,ident,field))
            for src,field,pin in touched:
                if decoded[src][field][pin] != entities[src][field][pin]: raise ValueError((key,src,field,pin))
        return verify
    return apply


def build(owners,presets,tools,output,header,placements):
    pure, mixed = set(),set()
    for (key,*_), graph, types, _ in variants(presets):
        (pure if pure_preset(graph,types) else mixed).add(key)
    factories = (pure-mixed) | {NATIVE_SETTER}
    # Each active TEMP/blueprint pair is validated. Duplicate mounted resources
    # must yield equal bindings and content within their destination chunk.
    tasks = []
    for identity, graph, types, parts in variants(owners):
        selected = groups(graph,types,parts,factories,mixed)
        if selected: tasks.append((identity,selected))
    def generate(task):
        (key,archive,bp,mount),selected = task
        with tempfile.TemporaryDirectory() as name:
            folder=Path(name)
            for loc,asset,kind in ((archive,key,"TEMP"),(mount,bp,"TBLU")):
                base=owners/Path(loc).stem
                meta,=base.rglob(f"{asset}.{kind}.meta")
                shutil.copyfile(meta,folder/meta.name)
                shutil.copyfile(base/f"{asset}.{kind}.json",folder/f"{asset}.{kind}.json")
            from CheckTalkPrompts import load_asset
            meta={key:folder/(key+".TEMP.meta")}
            graph,_,_=load_asset(folder,meta,key)
            bindings=[]
            try:
                emit_patch(folder,meta,tools,folder/"patch",key,archive,{},edit_entities=editor(key,graph,selected,bindings))
            except Exception as exc:
                raise RuntimeError(f"{key} / {archive}: variation round trip failed") from exc
            patch,=(folder/"patch").rglob("*.entity.patch.json")
            return patch.relative_to(folder/"patch"),patch.read_bytes(),bindings,archive
    artifacts, rows, placements_rows = {},set(),set()
    with ThreadPoolExecutor(max_workers=3) as pool:
        for path, data, bindings, archive in pool.map(generate,tasks):
            if path in artifacts and artifacts[path]!=data: raise ValueError(f"{path}: conflicting mounted variants")
            artifacts[path]=data
            rows.update(bindings)
            placements_rows.update((path.name[:16],archive,*row[1:4]) for row in bindings)
    for path,data in artifacts.items():
        dest=output/path
        dest.parent.mkdir(parents=True,exist_ok=True)
        dest.write_bytes(data)
    header.write_text("// Generated by tools/BuildActorVariations.py.\n"+"".join(
        "    {"+", ".join("0x"+f+"ull" for f in row)+"},\n" for row in sorted(rows)),encoding="utf-8")
    with placements.open("w",encoding="utf-8",newline="") as stream:
        writer=csv.writer(stream,delimiter="\t",lineterminator="\n")
        writer.writerow(("mission_template","archive","mode","actor","native_setter"))
        writer.writerows(sorted(placements_rows))
    print(f"{len(artifacts)} patches, {len({r[:2] for r in rows})} actor groups, {len(rows)} native setter bindings")


if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    for name in ("owners","presets","tools","output","header","placements"):cli.add_argument(name,type=Path)
    build(*(p.resolve() for p in vars(cli.parse_args()).values()))
