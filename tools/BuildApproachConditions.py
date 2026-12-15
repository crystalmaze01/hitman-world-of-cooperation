"""Share authored NPC approach conditions while their owning story branch is active."""
import argparse
from collections import defaultdict

import csv
from pathlib import Path
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
from BuildProfessionRoutes import emit_patch, identifier
from CheckStoryRoutes import PLAIN, CONDITIONAL
from CheckApproachRoutes import CONTROL, DISTANCE, DRAMA, OPERATION, SPATIAL, STATE_GET, fields, find_templates, inventory, load_asset, local

ROLE = "0056529428461BF5"
POLL = "[assembly:/_pro/design/logic/valuebool.template?/valuebool_poll.entitytemplate].pc_"
BASIC = "[assembly:/_pro/design/logic/valuebool.template?/valuebool_basic.entitytemplate].pc_"
BOOL_OP = "[assembly:/_pro/design/logic/valuebool.template?/valuebool_operation.entitytemplate].pc_"


def criteria(graph, types, parts):
    nodes=graph["subEntities"]
    data=[fields(p) for p in parts]
    size=len(nodes)
    def links(index, name):
        value=data[index].get(name,[])
        return [local(x,size) for x in (value if isinstance(value,list) else [value])]
    def single(index, name):
        values=links(index,name)
        return values[0] if len(values)==1 else None
    consumers=defaultdict(list)
    owners=defaultdict(list)
    for i,typ in enumerate(types):
        if typ==CONTROL:
            for member in links(i,"m_States"): owners[member].append(i)
        if typ==OPERATION:
            for ref in set(links(i,"m_aValues")):
                if ref is not None and types[ref]==DISTANCE: consumers[ref].append(i)
    def supported_owner(branch):
        seen=set()
        while branch is not None:
            if len(owners[branch])!=1 or branch in seen: return False
            seen.add(branch)
            controller=owners[branch][0]
            members=links(controller,"m_States")
            if len(members)<2 or len(set(members))!=len(members) or any(
                i is None or types[i] not in (PLAIN,CONDITIONAL) or len(owners[i])!=1 for i in members
            ): return False
            gate=links(controller,"m_rEnableCondition")
            if not gate: return True
            if len(gate)!=1 or gate[0] is None: return False
            branch=gate[0]
        return False

    for cond,readers in sorted(consumers.items()):
        act=single(cond,"m_rActBehavior")
        if act is None: continue
        role=single(act,"m_pActor")
        if role is None or types[role]!=ROLE: continue
        actor=single(role,"m_aActors")
        if actor is None: continue
        path=links(act,"m_aApproachPath")
        if any(i is None or types[i] not in {SPATIAL,"006935F3470B864A"} for i in path): continue
        seen=set()
        parent=act
        while parent is not None and types[parent]!=DRAMA and parent not in seen:
            seen.add(parent)
            parent=local(nodes[parent]["logicalParent"],size)
        if parent is None or types[parent]!=DRAMA: continue
        gate=single(parent,"m_EnableConditions")
        if gate is None or types[gate]!=STATE_GET: continue
        branch=single(gate,"m_rState")
        if branch is None or not supported_owner(branch): continue
        yield cond,act,role,actor,owners[branch][0],branch,readers,path


def make_editor(key,graph,specs,bindings):
    ids=[f"{n['entityId']:016x}" for n in graph["subEntities"]]
    root=ids[graph["rootEntityIndex"]]
    def apply(entities):
        added={}
        consumed={}
        for cond,act,role,actor,controller,branch,readers,path in specs:
            original=ids[cond]
            names=("use native","host reached","local input","shared result","passed","failed","query")
            native,remote,local_gate,result,yes,no,poll=[identifier(key,original,"approach "+n) for n in names]
            parent=entities[original]["parent"]
            def add(ident,kind,title,properties,events=None):
                if ident in entities: raise ValueError(f"Existing generated entity {ident}")
                e=dict(parent=parent,name="WOC approach "+title,factory=kind+"entitytype",blueprint=kind+"entityblueprint",
                       properties=properties)
                if events:e["events"]=events
                added[ident]=entities[ident]=e
            for ident,title,value in ((native,"use native",True),(remote,"host result",False),
                                      (yes,"local positive",False),(no,"local negative",False)):
                add(ident,BASIC,title,{"m_bValue":{"type":"bool","value":value}})
            for ident,title,mode,values in ((local_gate,"local input","ALL",[native,original]),
                                            (result,"shared result","ANY",[local_gate,remote])):
                add(ident,BOOL_OP,title,{"m_eEvaluation":{"type":"ZValueBool_Operation_Signal.EEvaluationType","value":mode},
                                         "m_aValues":{"type":"TArray<SEntityTemplateReference>","value":values,"postInit":True}})
            add(poll,POLL,"query",{"m_rValueEntity":{"type":"SEntityTemplateReference","value":original}},
                {"PollTrue":{"SetTrue":[yes]},"PollFalse":{"SetTrue":[no]}})
            for i in readers:
                field=entities[ids[i]]["properties"]["m_aValues"]
                assert original in field["value"]
                field["value"]=[result if x==original else x for x in field["value"]]
                consumed[ids[i]]=field
            bindings.append((root,native,remote,yes,no,poll,original,ids[act],ids[role],ids[actor],
                             ids[controller],ids[branch],local_gate,result))
        def verify(decoded):
            for ident,expected in added.items():
                actual=decoded[ident]
                assert actual["parent"]==expected["parent"]
                for name,p in expected["properties"].items():
                    assert actual["properties"][name]["value"]==p["value"]
                assert actual.get("events",{})==expected.get("events",{})
            for ident,field in consumed.items():
                assert decoded[ident]["properties"]["m_aValues"]["value"]==field["value"]
        return verify
    return apply


def build(folder,tools,output,header,placements,runtime=None):
    rows,bindings=[],[]
    candidates=inventory(folder,"candidates.tsv")
    if runtime:
        if set(map(tuple,candidates))!=set.intersection(*(set(find_templates(runtime,k)) for k in (DISTANCE,DRAMA,CONTROL))):
            raise ValueError("Incomplete active approach inventory")
    meta={p.name[:16]:p for p in folder.rglob("*.TEMP.meta")}
    for key,archive in candidates:
        graph,types,parts=load_asset(folder,meta,key)
        specs=list(criteria(graph,types,parts))
        if not specs: continue
        nodes=graph["subEntities"]
        for cond,act,role,actor,controller,branch,readers,path in specs:
            rows.append((key,archive,*(f"{nodes[i]['entityId']:016X}" for i in (cond,act,actor,controller,branch)),
                         nodes[actor]["entityName"],len(path),len(readers),fields(parts[cond]).get("m_fConditionValidDistance"),
                         "IMPLEMENTED — NOT TESTED"))
        emit_patch(folder,meta,tools,output,key,archive,{},edit_entities=make_editor(key,graph,specs,bindings))
    if not rows: raise ValueError("No compatible approach conditions")
    header.write_text("// Generated by tools/BuildApproachConditions.py.\n"+
                      "".join("    {"+", ".join("0x"+x+"ull" for x in row)+"},\n" for row in sorted(bindings)),encoding="utf-8")
    with placements.open("w",encoding="utf-8",newline="") as stream:
        writer=csv.writer(stream,delimiter="\t",lineterminator="\n")
        writer.writerow(("mission_template","archive","criterion","act","actor","controller","branch","performer",
                         "explicit_waypoints","consumers","explicit_radius","paired_game"))
        writer.writerows(rows)
    print(f"PASS {len(rows)} independently scoped approach criteria in {len(set(r[0] for r in rows))} templates "
          f"across {len(candidates)} candidates",flush=True)


if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    for name in ("assets","tools","output","header","placements"):cli.add_argument(name,type=Path)
    cli.add_argument("--runtime",type=Path)
    build(*(p.resolve() if p else None for p in vars(cli.parse_args()).values()))
