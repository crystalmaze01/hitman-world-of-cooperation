"""Build the shared native screenplay entry gates from installed mission and act graphs."""
import argparse
import csv
from collections import Counter,defaultdict
from pathlib import Path
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
from BuildApproachConditions import BASIC, POLL
from ScreenplayEffects import EffectGraph
from CheckVariationSetters import presets
from BuildCompositeActs import APPLY, MODE, MODE_ID, REQUEST
from BuildProfessionRoutes import emit_patch,identifier
from CheckActSequences import CONTROL, DRAMA, ROLE, SCREENPLAY, find_templates, inventory, load_asset, sequences

ENTITY="[modules:/zentity.class].pc_"


def native_interfaces(contracts):
    checks = defaultdict(list)
    outputs = {}
    with contracts.open(encoding="utf-8", newline="") as stream:
        for row in csv.DictReader(stream, delimiter="\t"):
            key = row["act_template"]
            checks[key].append(row["state_alias_factory"] == "00DBE029A2634978" and row["start_forwardings"] == "1")
            pins = set(row["public_outputs"].split("|"))
            outputs[key] = pins if key not in outputs else outputs[key] & pins
    return {key for key, variants in checks.items() if all(variants)}, outputs


def phase_groups(graph, types, parts, supported, public_outputs=None, *, effects=None):
    found=list(sequences(graph,types,parts))
    if effects is not None:
        candidates = list(sequences(graph,types,parts,inspect_siblings=True))
        if candidates:
            wiring = EffectGraph(graph, types, parts, presets())
            for seq in candidates:
                extra = wiring.speech_branch(seq)
                if extra:
                    found.append(seq)
                    effects[seq.drama] = extra.live
    ownership=Counter(act for row in found for act in row[5])
    incoming=defaultdict(list)
    for table,field in (("pinConnections","events"),("inputPinForwardings","inputCopying")):
        for pin in graph[table]:
            incoming[pin["toID"],pin["toPinName"]].append(
                (pin["fromID"],pin["fromPinName"],field,pin["constantPinValue"]["$type"]=="void"))
    for seq in found:
        drama,screen,owner,branch,actor,acts,ending,member,alts,transitions=seq
        if any(types[a] not in supported or ownership[a]!=1 for a in acts):continue
        if public_outputs is not None and any(pin in ("OnActDone", "OnReached") and
                pin not in public_outputs.get(types[source], ()) for source, pin, _, _ in transitions):
            continue
        source,end_cue,end_target,end_pin=transitions[-1]
        slots=[(a,"Start",incoming[a,"Start"]) for a in acts]
        # A screenplay's own Done belongs to this single sequence. A state
        # setter may serve unrelated dramas; replace only the proven final edge.
        ends=(incoming[end_target,end_pin] if ending=="screenplay done" else
              [(source,end_cue,"events",True)])
        slots.append((end_target,end_pin,ends))
        if any(not edges or any(not plain or not 0<=src<len(types) for src,pin,field,plain in edges)
               for target,action,edges in slots):continue
        yield drama,screen,owner,branch,actor,slots


def editor(key,graph,groups,bindings,nested=None, *, effects=None,effect_bindings=None):
    nested=nested or {}
    ids=[f"{n['entityId']:016x}" for n in graph["subEntities"]]
    root=ids[graph["rootEntityIndex"]]
    def apply(entities):
        added={}
        replaced=[]
        overrides={}
        def add(i,parent,kind,name,**kwargs):
            if i in entities:raise ValueError(f"{key}: duplicate phase helper {i}")
            entity=dict(parent=parent,name="WOC act "+name,factory=kind+"entitytype",blueprint=kind+"entityblueprint",**kwargs)
            entities[i]=added[i]=entity
        def flag(i,parent,name,value=False):
            add(i,parent,BASIC,name,properties={"m_bValue":{"type":"bool","value":value}})
        for drama,screen,owner,branch,actor,slots in groups:
            parent=ids[drama]
            def token(name):return identifier(key,parent,"phase "+name)
            mode,done=token("native"),token("completed")
            flag(mode,parent,"use native starts",True)
            flag(done,parent,"completion receipt")
            expanded=[]
            for target,action,edges in slots:
                primary,fallback,inner_poll=nested.get(target,("","","")) if action=="Start" else ("","","")
                expanded.append((target,action,edges,primary,inner_poll))
                if not fallback:continue
                properties=entities[ids[target]].setdefault("properties",{})
                if MODE in properties or MODE_ID in properties:raise ValueError(f"{key}: competing fallback authority")
                properties[MODE_ID]={"type":"SEntityTemplateReference","value":mode}
                overrides[ids[target]]=mode
                expanded.append((target,APPLY,[],fallback,inner_poll))
            for source,pin,target,action in (effects or {}).get(drama, ()):
                label = " ".join((ids[source],pin,ids[target],action))
                relay,poll,observed = [token(label + " " + name) for name in ("effect","gate","notice")]
                flag(observed,relay,"native effect signal")
                add(relay,parent,ENTITY,"live effect",inputCopying={
                    action:{"Poll":[poll]}, "WOCApply":{"SetTrue":[observed],action:[ids[target]]}})
                add(poll,relay,POLL,"live effect authority",properties={
                    "m_rValueEntity":{"type":"SEntityTemplateReference","value":mode}},
                    events={"PollTrue":{"WOCApply":[relay]}})
                targets=entities[ids[source]]["events"][pin][action]
                if targets.count(ids[target])!=1:
                    raise ValueError(f"{key}: ambiguous live effect source")
                targets[targets.index(ids[target])]=relay
                replaced.append((ids[source],"events",pin,action))
                effect_bindings.append((root,mode,relay,poll,observed,ids[target]))
            pending=[token(f"pending {i}") for i in range(len(expanded))]
            for i,(target,action,edges,state_child,inner_poll) in enumerate(expanded):
                relay,poll=token(f"relay {i}"),token(f"poll {i}")
                last=i+1==len(expanded)
                flag(pending[i],relay,"deferred input")
                outputs={"SetFalse":list(pending)}
                outputs.setdefault(action,[]).append(ids[target])
                outputs.setdefault("SetTrue" if last else "SetFalse",[]).append(done)
                add(relay,parent,ENTITY,"entry",inputCopying={action:{"Poll":[poll]},"WOCApply":outputs})
                add(poll,relay,POLL,"check authority",properties={"m_rValueEntity":{"type":"SEntityTemplateReference","value":mode}},
                    events={"PollTrue":{"WOCApply":[relay]},
                            "PollFalse":{"SetFalse":pending[:i]+pending[i+1:],"SetTrue":[pending[i]]}})
                if action==APPLY:
                    events=entities[ids[target]].setdefault("events",{})
                    if REQUEST in events:raise ValueError(f"{key}: duplicate fallback request")
                    events[REQUEST]={action:[relay]}
                    replaced.append((ids[target],"events",REQUEST,action))
                for source,pin,field,_ in edges:
                    targets=entities[ids[source]][field][pin][action]
                    if targets.count(ids[target])!=1: raise ValueError(f"{key}: ambiguous input on {ids[target]}")
                    targets[targets.index(ids[target])]=relay
                    replaced.append((ids[source],field,pin,action))
                bindings.append((root,mode,done,ids[owner],ids[branch],ids[screen],ids[actor],
                                 relay,poll,pending[i],ids[target],state_child or "0",inner_poll or "0",i,last))
        def verify(decoded):
            for ident,entity in added.items():
                actual=decoded[ident]
                assert actual["parent"]==entity["parent"]
                for k in ("inputCopying","events"):
                    assert actual.get(k,{})==entity.get(k,{})
                for k,p in entity.get("properties",{}).items():assert actual["properties"][k]["value"]==p["value"]
            for target,mode in overrides.items():
                props=decoded[target]["properties"]
                assert props[MODE_ID]=={"type":"SEntityTemplateReference","value":mode}
            for source,field,pin,action in replaced:
                assert decoded[source][field][pin][action]==entities[source][field][pin][action]
        return verify
    return apply


def build(folder,contracts,tools,output,header,placements,runtime,composites=None,effect_header=None):
    candidates=inventory(folder,"candidates.tsv")
    if runtime and set(map(tuple,candidates))!=set.intersection(*(set(find_templates(runtime,k)) for k in (CONTROL,DRAMA,SCREENPLAY,ROLE))):
        raise ValueError("Incomplete installed screenplay inventory")
    composites=composites or Path(__file__).resolve().parents[1]/"validation/composite-acts.tsv"
    with composites.open(encoding="utf-8",newline="") as stream:
        nested={r["act_template"]:(r["primary_child"],r["fallback_child"],r["fallback_poll"])
                for r in csv.DictReader(stream,delimiter="\t")}
    supported,public_outputs=native_interfaces(contracts)
    supported.update(nested)
    meta={p.name[:16]:p for p in folder.rglob("*.TEMP.meta")}
    bindings=[];rows=[];live=[]
    for key,archive in candidates:
        graph,types,parts=load_asset(folder,meta,key)
        effects={}
        groups=list(phase_groups(graph,types,parts,supported,public_outputs,effects=effects))
        if not groups:continue
        emit_patch(folder,meta,tools,output,key,archive,{},edit_entities=editor(key,graph,groups,bindings,{i:nested[t] for i,t in enumerate(types) if t in nested},effects=effects,effect_bindings=live))
        for drama,screen,owner,branch,actor,slots in groups:
            n=graph["subEntities"]
            rows.append((key,archive,f"{n[drama]['entityId']:016X}",n[actor]["entityName"],len(slots)-1,
                         sum(len(edges) for _,_,edges in slots),sum(bool(nested.get(types[a],("","",""))[1]) for a,_,_ in slots[:-1]),slots[-1][1],"IMPLEMENTED — NOT TESTED"))
    if not rows:raise ValueError("No compatible sequences")
    header.write_text("// Generated by tools/BuildActPhases.py.\n"+"".join(
        "    {"+", ".join("0x"+f+"ull" for f in row[:-2])+", "+str(row[-2])+", "+("true" if row[-1] else "false")+"},\n"
        for row in sorted(bindings,key=lambda r:(r[1],r[-2]))),encoding="utf-8")
    effect_header=effect_header or header.with_name("ActEffectBindings.inc")
    effect_header.write_text("// Generated by tools/BuildActPhases.py.\n"+"".join(
        "    {"+", ".join("0x"+f+"ull" for f in row)+"},\n" for row in sorted(live)),encoding="utf-8")
    print(f"{len(live)} live effect bindings")
    with placements.open("w",encoding="utf-8",newline="") as stream:
        writer=csv.writer(stream,delimiter="\t",lineterminator="\n")
        writer.writerow(("mission_template","archive","drama","performer","acts","guarded_inputs","item_fallbacks","terminal_input","paired_game"))
        writer.writerows(rows)
    print(f"PASS {len(rows)} sequences in {len(set(r[0] for r in rows))} templates, {len(bindings)} act/terminal entries.")


if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    for name in ("assets","contracts","tools","output","header","placements"):cli.add_argument(name,type=Path)
    cli.add_argument("--runtime",type=Path)
    cli.add_argument("--composites",type=Path)
    cli.add_argument("--effect-header",type=Path)
    build(*(p.resolve() if p else None for p in vars(cli.parse_args()).values()))
