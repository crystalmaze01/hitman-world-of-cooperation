"""Inventory single-performer screenplay chains and their authored progression cues and destinations."""
import argparse
import csv
from collections import Counter, defaultdict
from itertools import chain
from pathlib import Path
from typing import NamedTuple
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
from BuildApproachConditions import CONTROL, DRAMA, ROLE, STATE_GET, fields, find_templates, inventory, load_asset, local

SCREENPLAY="008A0707108A3FB0"
STATE_SET="007A1C7B4863E67C"


class Sequence(NamedTuple):
    drama: int
    screen: int
    owner: int
    branch: int
    actor: int
    acts: list
    ending: str
    member: int
    alternatives: list
    # (source, original output pin, destination, original input pin)
    transitions: list


ACT_CUES = ("OnActTimeout", "OnActDone", "OnReached")


def sequences(graph,types,parts, *, inspect_siblings=False):
    nodes=graph["subEntities"]
    size=len(nodes)
    data=[fields(part) for part in parts]
    def links(index,field):
        value=data[index].get(field,[])
        return [local(x,size) for x in (value if isinstance(value,list) else [value])]
    def single(index,field):
        values=links(index,field)
        return values[0] if len(values)==1 else None
    def drama_parent(index):
        seen=set()
        while index is not None and index not in seen:
            if types[index]==DRAMA: return index
            seen.add(index)
            index=local(nodes[index]["logicalParent"],size)
        return None

    owners=defaultdict(list)
    for i,typ in enumerate(types):
        if typ==CONTROL:
            for branch in links(i,"m_States"): owners[branch].append(i)
    outputs=defaultdict(list); starters=defaultdict(list)
    forwarded = {(edge["fromID"], edge["fromPinName"])
                 for edge in graph.get("outputPinForwardings", [])}
    done_sources = Counter()
    for edge in chain(graph["pinConnections"], graph["inputPinForwardings"]):
        if edge["toPinName"] == "Done":
            done_sources[edge["toID"]] += 1
    for p in graph["pinConnections"]:
        a,b=p["fromID"],p["toID"]
        if not (0<=a<size and 0<=b<size):
            forwarded.add((a, p["fromPinName"]))
            continue
        pin,target=p["fromPinName"],p["toPinName"]
        empty=p["constantPinValue"]["$type"]=="void"
        outputs[a,pin].append((b,target,empty))
        if target=="Start": starters[b].append((a,pin,empty))
    for p in graph["inputPinForwardings"]:
        if p["toPinName"]=="Start" and 0<=p["toID"]<size:
            starters[p["toID"]].append((p["fromID"],p["fromPinName"],False))
    readers=Counter(single(i,"m_rDrama") for i,t in enumerate(types) if t==DRAMA)
    for drama,typ in enumerate(types):
        if typ!=DRAMA: continue
        screenplay=single(drama,"m_rDrama")
        if screenplay is None or types[screenplay]!=SCREENPLAY or readers[screenplay]!=1:continue
        enable=single(drama,"m_EnableConditions")
        if enable is None or types[enable]!=STATE_GET:continue
        branch=single(enable,"m_rState")
        if branch is None or len(owners[branch])!=1:continue
        controller=owners[branch][0]
        def trace(expanded, *, diagnostic=False):
            origin = screenplay
            phases = []
            transitions = []
            alternate = []
            performer = None
            while True:
                pins = ACT_CUES if expanded else ("OnActTimeout",)
                if origin == screenplay:
                    pins = ("OnStart",)
                # Independent outputs on the progression cue require their own
                # causal treatment. Leave such new placements entirely native.
                if expanded and any((origin, pin) in forwarded for pin in pins):
                    return None
                edges = [(pin, *edge) for pin in pins for edge in outputs[origin, pin]]
                if diagnostic:
                    # Explore related outputs for the audit. The patch builder
                    # only accepts the independently validated strict paths.
                    edges = [edge for edge in edges if edge[2] == "Start" or
                             (edge[1] == screenplay and edge[2] == "Done") or
                             (types[edge[1]] == STATE_SET and edge[2] == "SetTrue")]
                if len(edges) != 1:
                    return None
                pin, target, action, plain = edges[0]
                if not plain:
                    return None
                transitions.append((origin, pin, target, action))
                if phases and target == screenplay and action == "Done":
                    if expanded and not diagnostic and done_sources[target] != 1:
                        return None
                    return Sequence(drama, screenplay, controller, branch, performer, phases,
                                    "screenplay done", target, alternate, transitions)
                if phases and types[target] == STATE_SET and action == "SetTrue":
                    member = single(target, "m_rState")
                    if member is not None and owners[member] == [controller]:
                        return Sequence(drama, screenplay, controller, branch, performer, phases,
                                        "same-controller state", member, alternate, transitions)
                    return None
                if action != "Start" or drama_parent(target) != drama or target in phases:
                    return None
                role = single(target, "m_pActor")
                if role is None or types[role] != ROLE:
                    return None
                actor = single(role, "m_aActors")
                if actor is None or (performer is not None and actor != performer):
                    return None
                alternate.extend((target, a, f, is_plain) for a, f, is_plain in starters[target]
                                 if (a, f, is_plain) != (origin, pin, True))
                performer = actor
                phases.append(target)
                origin = target

        # Preserve controlled timeout paths, including their native alternate
        # inputs. Infer a different progression cue only on an unambiguous chain.
        result = trace(False) or trace(True)
        if inspect_siblings:
            if result is not None:
                continue
            result = trace(True, diagnostic=True)
        if result is not None:
            yield result


def sibling_effects(graph, types, parts):
    """List actual outgoing edges associated with an otherwise linear cue path."""
    outgoing = defaultdict(list)
    for table in ("pinConnections", "outputPinForwardings"):
        for edge in graph.get(table, []):
            outgoing[edge["fromID"]].append((table, edge))
    for seq in sequences(graph, types, parts, inspect_siblings=True):
        for source, cue, dest, action in seq.transitions:
            for table, edge in outgoing[source]:
                pin, target, input_pin = edge["fromPinName"], edge["toID"], edge["toPinName"]
                if table == "pinConnections" and (pin, target, input_pin) == (cue, dest, action):
                    continue
                yield seq.drama, source, cue, dest, action, pin, target, input_pin, table, edge["constantPinValue"]["$type"]


def audit(folder,destination,runtime,contracts=None,composites=None,fanout_report=None):
    from ScreenplayEffects import EffectGraph
    from CheckVariationSetters import presets
    known_presets = presets()
    nested=set()
    if composites is not None:
        if contracts is None:raise ValueError("Composite state requires the matching outer action contracts")
        with composites.open(encoding="utf-8",newline="") as stream:
            nested={row["act_template"] for row in csv.DictReader(stream,delimiter="\t")}
    supported=None
    if contracts is not None:
        variants=defaultdict(list)
        with contracts.open(encoding="utf-8",newline="") as stream:
            for row in csv.DictReader(stream,delimiter="\t"):
                good=row["state_alias_factory"]=="00DBE029A2634978" and row["start_forwardings"]=="1"
                variants[row["act_template"]].append(good)
        supported={key for key,checks in variants.items() if all(checks)}
    candidates=inventory(folder,"candidates.tsv")
    if runtime:
        active=set.intersection(*(set(find_templates(runtime,k)) for k in (CONTROL,DRAMA,SCREENPLAY,ROLE)))
        if set(map(tuple,candidates))!=active:raise ValueError("Incomplete installed phase inventory")
    metadata={p.name[:16]:p for p in folder.rglob("*.TEMP.meta")}
    rows=[]
    side_effects=[]
    for key,archive in candidates:
        graph,types,parts=load_asset(folder,metadata,key)
        nodes=graph["subEntities"]
        def ident(i):return f"{nodes[i]['entityId']:016X}"
        selected = list(sequences(graph, types, parts))
        handled = {}
        candidates_with_siblings = list(sequences(graph, types, parts, inspect_siblings=True))
        if candidates_with_siblings:
            wiring = EffectGraph(graph, types, parts, known_presets)
            for seq in candidates_with_siblings:
                effect = wiring.speech_branch(seq)
                if effect:
                    selected.append(seq)
                    handled[seq.drama] = set(effect.on_start)
        if fanout_report is not None:
            for drama, source, cue, dest, action, pin, target, input_pin, table, kind in sibling_effects(graph, types, parts):
                endpoint = ident(target) if 0 <= target < len(nodes) else str(target)
                side_effects.append((key, ident(drama), ident(source), cue, ident(dest), action, pin,
                                     endpoint, input_pin, table, kind, "same signal" if pin == cue else "separate signal",
                                     "native actor phase" if (source,pin,target,input_pin) in handled.get(drama, ()) else
                                     "host speech decision" if drama in handled else "unresolved"))
        for drama,screen,owner,branch,actor,phases,ending,target,alternatives,transitions in selected:
            rows.append((key,archive,ident(drama),ident(screen),ident(owner),ident(branch),ident(actor),
                         nodes[actor]["entityName"],",".join(map(ident,phases)),ending,ident(target),
                         "|".join(f"{ident(a) if 0<=a<len(nodes) else 'root'}.{pin}>{ident(t)}.Start"
                                  + ("" if plain else " (constant or forwarding)")
                                  for t,a,pin,plain in alternatives),
                         "not inspected" if supported is None else
                         "readable" if all(types[a] in supported for a in phases) else
                         "nested child" if all(types[a] in supported or types[a] in nested for a in phases) else "unresolved", "|".join(pin for _,pin,_,_ in transitions)))
    with destination.open("w",encoding="utf-8",newline="") as stream:
        writer=csv.writer(stream,delimiter="\t",lineterminator="\n")
        writer.writerow(("mission_template","archive","drama","screenplay","controller","branch","actor",
                         "performer","ordered_acts","destination","target","alternate_starts","phase_state","progression_cues"))
        writer.writerows(rows)
    if fanout_report is not None:
        with fanout_report.open("w",encoding="utf-8",newline="") as stream:
            writer=csv.writer(stream,delimiter="\t",lineterminator="\n")
            writer.writerow(("mission_template","drama","source","progression_cue","progression_target","progression_input",
                             "effect_cue","effect_target","effect_input","table","payload_type","timing","classification"))
            writer.writerows(side_effects)
        print(f"{len(side_effects)} ancillary edges in {len({r[:2] for r in side_effects})} candidate chains")
    print(f"Identified {len(rows)} single-performer sequences across {len({r[0] for r in rows})} of {len(candidates)} candidate templates")


if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("assets",type=Path);cli.add_argument("output",type=Path);cli.add_argument("--runtime",type=Path)
    cli.add_argument("--contracts",type=Path)
    cli.add_argument("--composites",type=Path)
    cli.add_argument("--fanout-report",type=Path)
    args=cli.parse_args()
    audit(args.assets,args.output,args.runtime,args.contracts,args.composites,args.fanout_report)
