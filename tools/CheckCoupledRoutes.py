"""Find native drama completions that select two independent route controllers."""
import argparse
from collections import defaultdict, Counter
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from CheckActSequences import DRAMA, STATE_GET, STATE_SET, CONTROL, fields, local
from ActorVariationAssets import variants
from CheckStoryRoutes import PLAIN, CONDITIONAL


def bindings(graph, types, parts):
    n=len(types)
    data=list(map(fields,parts))
    nodes=graph["subEntities"]
    counts=Counter(node["entityId"] for node in nodes)

    def refs(i,field):
        v=data[i].get(field,[])
        return [local(x,n) for x in (v if isinstance(v,list) else [v])]

    def unique(i,field):
        result=refs(i,field)
        return result[0] if len(result)==1 else None

    members={i:refs(i,"m_States") for i,t in enumerate(types) if t==CONTROL}
    owners=defaultdict(list)
    for i,group in members.items():
        for branch in group:
            owners[branch].append(i)

    def owner(branch):
        if branch is None or len(owners[branch])!=1:
            return None
        i=owners[branch][0]
        if len(members[i])>=2 and all(b is not None and types[b] in (PLAIN,CONDITIONAL)
                                      and len(owners[b])==1 for b in members[i]):
            return i

    writes=defaultdict(list)
    transitions=defaultdict(list)
    for edge in graph["pinConnections"]:
        source,sink=edge["fromID"],edge["toID"]
        if not (0<=source<n and 0<=sink<n) or edge["toPinName"]!="SetTrue":
            continue
        target=unique(sink,"m_rState") if types[sink]==STATE_SET else sink
        if target is None or types[target] not in (PLAIN,CONDITIONAL):
            continue
        writes[target].append(edge)
        if types[source]==DRAMA and edge["fromPinName"]=="OnDone":
            transitions[source].append((target,sink,edge["constantPinValue"]["$type"]=="void"))

    for source,actions in transitions.items():
        if len(actions)!=2 or not all(ok and types[sink]==STATE_SET and len(writes[branch])==1
                                      for branch,sink,ok in actions):
            continue
        (target,setter,_),(step,next_setter,_)=sorted(actions,key=lambda a:types[a[0]]!=CONDITIONAL)
        main,child=owner(target),owner(step)
        if main is None or child is None or types[target]!=CONDITIONAL or types[step]!=PLAIN:
            continue
        parent=unique(child,"m_rEnableCondition")
        root=owner(parent)
        if root is None or len({root,main,child})!=3 or types[parent]!=PLAIN:
            continue
        if any("m_rEnableCondition" in data[x] for x in (root,main)):
            continue
        idle=members[root][0]
        prior=unique(target,"m_rState")
        if idle==parent or types[idle]!=PLAIN or owner(prior)!=main or types[prior]!=PLAIN:
            continue
        gates=[unique(i,"m_rState") for i in refs(source,"m_EnableConditions")
               if i is not None and types[i]==STATE_GET]
        if len(gates)!=1 or owner(gates[0])!=child or gates[0]!=members[child][0] or gates[0]==step:
            continue
        if len(writes[parent])!=1 or writes[parent][0]["constantPinValue"]["$type"]!="void":
            continue
        keys=[graph["rootEntityIndex"],source,setter,next_setter,main,prior,target,root,idle,parent,child,gates[0],step]
        ids=tuple(nodes[i]["entityId"] for i in keys)
        if len(set(ids))==len(ids) and all(k and counts[k]==1 for k in ids[1:]):
            yield ids


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory",type=Path)
    parser.add_argument("output",type=Path)
    args=parser.parse_args()
    matches=set()
    count=0
    for (key,archive,_,_),graph,types,parts in variants(args.directory):
        count+=1
        for row in bindings(graph,types,parts):
            matches.add(row)
            print(f"{archive} {key} {row[1]:016X}")
    if not matches:
        raise SystemExit("No complete paired transitions")
    if len({(r[0],r[1]) for r in matches})!=len(matches):
        raise SystemExit("Conflicting route templates")
    args.output.write_bytes(("".join("    {"+",".join(f"0x{x:016X}ull" for x in row)+"},\n"
                                     for row in sorted(matches))).encode())
    print(f"templates={count} distinct_coupled_drama_bindings={len(matches)}")


if __name__=="__main__":
    main()