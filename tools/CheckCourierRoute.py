"""Verify the installed courier prerequisite, grave request and authored approach path."""
import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from CheckActSequences import sequences
from BuildStageConditions import fields, load_asset, local, stage_slots


class Graph:
    def __init__(self, folder, key):
        meta = {p.name[:16]:p for p in folder.rglob("*.TEMP.meta")}
        self.g, self.types, self.parts = load_asset(folder, meta, key)
        self.nodes = self.g["subEntities"]
        self.indices = {node["entityId"]:i for i,node in enumerate(self.nodes)}

    def props(self, ident):
        return fields(self.parts[self.indices[ident]])

    def refs(self, ident, field):
        value = self.props(ident)[field]
        values = value if isinstance(value, list) else [value]
        return [self.nodes[local(v,len(self.nodes))]["entityId"] for v in values]

    def edge(self, table, a, output, b, entry):
        return any(e["fromID"]==self.indices[a] and e["fromPinName"]==output and
                   e["toID"]==self.indices[b] and e["toPinName"]==entry and
                   e["constantPinValue"]["$type"]=="void" for e in self.g[table])


def check(stages, actors):
    guide = Graph(stages, "00E1C1FC63CCA361")
    stage, gate = 0x2822F910DECF2D0C, 0xBB6EAAFEF88D4E7D
    assert guide.refs(stage,"Completed") == [gate]
    assert guide.props(gate)["m_bUseInventory"] and guide.props(gate)["m_bIncludeItemHiddenInInventory"]
    assert guide.refs(stage,"UnlockConditions") == [0x0D536747EDEA09FF]
    assert any(owners==[guide.indices[stage]] for owners in stage_slots(guide.g,guide.types,guide.parts).values())
    print("PASS Courier stage uses the original inventory-aware player condition and a separate unlock")

    graph = Graph(actors, "00506E5E344E8BEB")
    setter, request, reset = 0xDCC58908696FA5E9,0x27DC5FA32574B964,0xC437C8138D36D2CE
    for drama in (0x21AB073E35FCA012,0x6F754EA285AA6289,0xEBACB238F13F6F10,0x6AD61BC3A7E1AF09):
        assert graph.edge("pinConnections",drama,"OnDone",setter,"SetTrue")
    assert graph.refs(setter,"m_aValueEntities")==graph.refs(reset,"m_aValueEntities")==[request]
    assert graph.refs(0x23DCB0B42D783CDA,"m_rValueEntity")==[request]
    assert graph.refs(0x0FE308CB71BF0085,"m_aValues")==[0x23DCB0B42D783CDA,0x757911871C2EE32D]
    assert graph.refs(0x757911871C2EE32D,"m_rState")==[0xFD4996E4B14BB361]
    assert graph.refs(0xD111331A493AC39D,"m_pCondition")==[0x0FE308CB71BF0085]
    assert graph.edge("outputPinForwardings",0xD111331A493AC39D,"TimeOut",0x1AC35C7981AB9C68,"SetTrue")
    assert graph.edge("pinConnections",0x1AC35C7981AB9C68,"SetTrue",0x9D2D3514138767F9,"SetTrue")
    print("PASS Four butler endings issue one visit request; the timer checks the request and Silvio's current loop")

    visit, screenplay, walk = 0x855BFC9A520D4F2A,0x8DAA9507534AD780,0xBE35E2092B257003
    assert graph.refs(visit,"m_rDrama")==[screenplay]
    assert graph.refs(visit,"m_EnableConditions")==[0xC16D9B6EECC4CFDE]
    assert graph.refs(0xC16D9B6EECC4CFDE,"m_rState")==[0xD89169C1F91CD0B5]
    assert graph.edge("pinConnections",screenplay,"OnStart",0xEF72C4581DA0C789,"Start")
    assert graph.edge("pinConnections",0xEF72C4581DA0C789,"OnActTimeout",walk,"Start")
    assert graph.refs(walk,"m_pActor")==[0x0504FD1D75961D38]
    assert graph.refs(0x0504FD1D75961D38,"m_aActors")==[0xE03979AB2A7BC928]
    waypoints=graph.refs(walk,"m_aApproachPath")
    assert len(set(waypoints))==len(waypoints)==10
    assert all(graph.types[graph.indices[w]]=="00A0A2026E9090BC" for w in waypoints)
    distance=0x534126CF88CAB447
    assert graph.refs(distance,"m_rActBehavior")==[walk]
    assert graph.props(distance)["m_fConditionValidDistance"]==5 and graph.props(distance)["m_bUseDistanceOnPath"]
    assert graph.refs(0xAFA7FF653EBF91A2,"m_aValues")==[distance]
    assert graph.edge("outputPinForwardings",0xAFA7FF653EBF91A2,"OnTrue",visit,"SilvioWentTorGrave")
    assert graph.edge("pinConnections",visit,"SilvioWentTorGrave",reset,"SetFalse")
    assert graph.edge("pinConnections",visit,"OnDone",0x8BF5C0B734313491,"SetTrue")
    print("PASS Native phone act starts the ten-waypoint approach for Silvio; five-metre path distance clears the request; drama completion selects leaving")
    matches=[row for row in sequences(graph.g,graph.types,graph.parts) if row[0]==graph.indices[visit]]
    assert len(matches)==1
    _,_,controller,branch,actor,acts,ending,_,alternates,_=matches[0]
    assert controller==graph.indices[0xDEAB259FB8CA3505] and branch==graph.indices[0xD89169C1F91CD0B5]
    assert actor==graph.indices[0xE03979AB2A7BC928]
    assert acts==[graph.indices[k] for k in (0xEF72C4581DA0C789,walk,0x5861E74CA0F13C36)]
    assert ending=="screenplay done"
    assert {(a,p) for target,a,p,plain in alternates if plain and target==acts[-1]}=={
        (graph.indices[0xC03F9019C0AB8848],"OnTrue"),(graph.indices[0x8506F4DCEB1D968F],"OnActorReleased")}
    print("PASS Native skip condition and waypoint release can each start the final wait before the walk timer expires")


if __name__ == "__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("stage_assets",type=Path)
    cli.add_argument("actor_assets",type=Path)
    opts=cli.parse_args()
    check(opts.stage_assets,opts.actor_assets)
