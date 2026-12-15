"""Exercise authored alternate transitions and the generated native relay wiring."""
import copy
from pathlib import Path
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parent))
from BuildActPhases import CONTROL, DRAMA, ROLE, SCREENPLAY, phase_groups, editor
from BuildApproachConditions import STATE_GET
from TestStageConditions import ref, node


def connection(a,pin,b,action):
    return dict(fromID=a,fromPinName=pin,toID=b,toPinName=action,constantPinValue={"$type":"void"})


class ActPhases(unittest.TestCase):
    def setUp(self):
        self.types=[CONTROL,"state",STATE_GET,DRAMA,SCREENPLAY,ROLE,"actor","phone","walk","wait","skip","release"]
        self.parts=[node(m_States=[ref(1)]),node(),node(m_rState=ref(1)),
                    node(m_rDrama=ref(4),m_EnableConditions=[ref(2)]),node(),node(m_aActors=[ref(6)]),node(),
                    node(m_pActor=ref(5)),node(m_pActor=ref(5)),node(m_pActor=ref(5)),node(),node()]
        self.graph={"rootEntityIndex":0,"subEntities":[{"entityId":i+1,"logicalParent":ref(3 if 7<=i<=9 else -1)} for i in range(len(self.types))],
                    "pinConnections":[connection(4,"OnStart",7,"Start"),connection(7,"OnActTimeout",8,"Start"),
                        connection(8,"OnActTimeout",9,"Start"),connection(9,"OnActTimeout",4,"Done"),
                        connection(10,"OnTrue",9,"Start"),connection(11,"OnActorReleased",9,"Start")],
                    "inputPinForwardings":[]}

    def groups(self):
        return list(phase_groups(self.graph,self.types,self.parts,{"phone","walk","wait"}))

    def test_graph_admits_both_early_entries_and_the_timer(self):
        group,=self.groups()
        self.assertEqual([(t,a,len(edges)) for t,a,edges in group[-1]],[(7,"Start",1),(8,"Start",1),(9,"Start",3),(4,"Done",1)])

    def test_forwarded_start_and_native_payload(self):
        p=connection(0,"SkipWalk",9,"Start")
        self.graph["inputPinForwardings"].append(p)
        group,=self.groups()
        self.assertIn((0,"SkipWalk","inputCopying",True),group[-1][2][2])
        p["constantPinValue"]["$type"]="bool"
        self.assertFalse(self.groups())

    def test_ambiguous_performer_or_unreadable_act_keeps_whole_chain_native(self):
        self.parts[5]=node(m_aActors=[ref(6),ref(11)])
        self.assertFalse(self.groups())
        self.parts[5]=node(m_aActors=[ref(6)])
        self.types[8]="unknown"
        self.assertFalse(self.groups())

    def test_an_interruption_is_not_a_successful_terminal(self):
        self.graph["pinConnections"][3]["fromPinName"]="OnTerminate"
        self.assertFalse(self.groups())

    def test_completion_and_arrival_follow_original_targets(self):
        edges = self.graph["pinConnections"]
        edges[1]["fromPinName"] = "OnActDone"
        edges[2]["fromPinName"] = "OnReached"
        edges[3]["fromPinName"] = "OnActDone"
        group, = self.groups()
        self.assertIn((7, "OnActDone", "events", True), group[-1][1][2])
        self.assertIn((8, "OnReached", "events", True), group[-1][2][2])
        self.assertEqual(group[-1][-1], (4, "Done", [(9, "OnActDone", "events", True)]))

    def test_new_cue_requires_a_matching_public_interface(self):
        self.graph["pinConnections"][2]["fromPinName"] = "OnReached"
        known = {"phone", "walk", "wait"}
        self.assertFalse(list(phase_groups(self.graph, self.types, self.parts, known, {"walk": {"OnActDone"}})))
        self.assertTrue(list(phase_groups(self.graph, self.types, self.parts, known, {"walk": {"OnReached"}})))

    def test_new_cue_preserves_parallel_outputs_and_external_forwarding(self):
        edges = self.graph["pinConnections"]
        edges[1]["fromPinName"] = "OnActDone"
        for other in (connection(7, "OnActDone", 10, "Poll"), connection(7, "OnReached", 9, "Start")):
            edges.append(other)
            self.assertFalse(self.groups())
            edges.pop()
        self.graph["outputPinForwardings"] = [connection(7, "OnActDone", 0, "StartScene")]
        self.assertFalse(self.groups())

    def test_mixed_cue_with_an_external_edge_or_abort_terminal_stays_native(self):
        edges = self.graph["pinConnections"]
        edges[1]["fromPinName"] = "OnActDone"
        edges.append(connection(7, "OnActDone", -1, "Delivered"))
        self.assertFalse(self.groups())
        edges[-1] = connection(11, "OnAbort", 4, "Done")
        self.assertFalse(self.groups())

    def test_sibling_audit_keeps_same_signal_and_later_animation_effects_distinct(self):
        from CheckActSequences import sibling_effects
        edges = self.graph["pinConnections"]
        edges[1]["fromPinName"] = "OnActDone"
        edges.extend([connection(7, "OnActDone", 11, "Poll"), connection(7, "Sound", 10, "Play")])
        self.assertFalse(self.groups())
        observations = list(sibling_effects(self.graph, self.types, self.parts))
        self.assertEqual([(edge[2], *edge[5:8]) for edge in observations],
                         [("OnActDone","OnActDone",11,"Poll"), ("OnActDone","Sound",10,"Play")])

    def test_mixed_cue_cycle_and_payload_stay_native(self):
        edges = self.graph["pinConnections"]
        edges[1]["fromPinName"] = "OnReached"
        edges[1]["constantPinValue"]["$type"] = "bool"
        self.assertFalse(self.groups())
        edges[1]["constantPinValue"]["$type"] = "void"
        edges[2]["toID"] = 7
        self.assertFalse(self.groups())

    def test_ending_only_reroutes_the_exact_member_setter_input(self):
        from CheckActSequences import STATE_SET
        self.types[10] = STATE_SET
        self.parts[10] = node(m_rState=ref(1))
        edges = self.graph["pinConnections"]
        edges[3] = connection(9, "OnActDone", 10, "SetTrue")
        edges.append(connection(11, "OnReached", 10, "SetTrue"))
        group, = self.groups()
        self.assertEqual(group[-1][-1], (10, "SetTrue", [(9, "OnActDone", "events", True)]))

    def test_stock_and_guest_dispatch_the_same_native_targets_once(self):
        ids=[f"{i+1:016x}" for i in range(len(self.types))]
        entities={k:{} for k in ids}
        for p in self.graph["pinConnections"]:
            events=entities[ids[p["fromID"]]].setdefault("events",{})
            events.setdefault(p["fromPinName"],{}).setdefault(p["toPinName"],[]).append(ids[p["toID"]])
        bindings=[]
        verify=editor("0000000000000001",self.graph,self.groups(),bindings)(entities)
        verify(copy.deepcopy(entities))
        mode,done=bindings[0][1:3]
        flags={k:e["properties"]["m_bValue"]["value"] for k,e in entities.items() if "m_bValue" in e.get("properties",{})}
        actions=[]
        def fanout(pins):
            for pin,targets in pins.items():
                for target in targets: signal(target,pin)
        def signal(k,pin):
            e=entities[k]
            if k in flags:
                flags[k]={"SetTrue":True,"SetFalse":False}[pin]
            elif pin=="Poll" and "m_rValueEntity" in e.get("properties",{}):
                cond=e["properties"]["m_rValueEntity"]["value"]
                fanout(e["events"]["PollTrue" if flags[cond] else "PollFalse"])
            elif pin in e.get("inputCopying",{}): fanout(e["inputCopying"][pin])
            else: actions.append((k,pin))
        # A later request for an earlier slot must win when returning to solo.
        # Both repeated and out-of-order local signals are possible.
        flags[mode]=False
        for indices in ((2, 0), (1, 1, 0), (3, 0, 3)):
            for idx in indices:
                signal(bindings[idx][7], "Done" if idx == 3 else "Start")
                self.assertEqual([j for j,row in enumerate(bindings) if flags[row[9]]], [idx])
        for source,pin in [(8,"OnActTimeout"),(10,"OnTrue"),(11,"OnActorReleased")]:
            flags[mode]=True; actions.clear()
            fanout(entities[ids[source]]["events"][pin])
            self.assertEqual(actions,[(ids[9],"Start")])
            flags[mode]=False; actions.clear()
            fanout(entities[ids[source]]["events"][pin])
            self.assertEqual(actions,[])
            self.assertTrue(flags[bindings[2][9]])
            signal(bindings[2][7],"WOCApply")
            self.assertEqual(actions,[(ids[9],"Start")])
            self.assertFalse(any(flags[row[9]] for row in bindings))
            fanout(entities[ids[9]]["events"]["OnActTimeout"])
            self.assertFalse(flags[done])
            signal(bindings[3][7],"WOCApply")
            self.assertTrue(flags[done])
            self.assertEqual(actions[-1],(ids[4],"Done"))
            signal(bindings[0][7],"WOCApply")
            self.assertFalse(flags[done])


if __name__=="__main__":
    unittest.main()
