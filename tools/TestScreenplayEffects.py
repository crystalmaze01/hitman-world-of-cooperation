"""Verify live speech and the original actor-start wiring for streamed actions."""
import copy
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from BuildActPhases import editor, phase_groups
from CheckActSequences import sequences
from CheckVariationSetters import ENTITY, NATIVE_SETTER, pure_preset
from ScreenplayEffects import BOOL_POLL, RECEIVER, SPEAK, TRANSMIT, EffectGraph
import TestActPhases as fixtures
from TestActPhases import connection
from TestStageConditions import node, ref



class SpeechEffects(unittest.TestCase):
    def setUp(self):
        fixture = fixtures.ActPhases()
        fixture.setUp()
        self.g, self.t, self.p = fixture.graph, fixture.types, fixture.parts
        self.g["outputPinForwardings"] = []
        self.edges = self.g["pinConnections"]
        self.edges[3]["fromPinName"] = "OnActDone"
        self.t += [BOOL_POLL, SPEAK, TRANSMIT, RECEIVER, "preset"]
        self.p += [node(), node(m_rActor=ref(6)), node(m_Receivers=[ref(15)]), node(), node(m_rActor=ref(6))]
        self.g["subEntities"] += [dict(entityId=i+1, logicalParent=ref(3)) for i in range(12,17)]
        self.edges.extend([connection(9, "OnActDone", 12, "Poll"), connection(12,"PollFalse",13,"Start"),
                           connection(12,"PollTrue",4,"Done"), connection(13,"Completed",4,"Done"),
                           connection(13,"Aborted",4,"Done"), connection(8,"OnStart",14,"TransmitEvent"),
                           connection(15,"EventReceived",16,"Set")])

    def selected(self):
        seq, = sequences(self.g, self.t, self.p, inspect_siblings=True)
        return EffectGraph(self.g, self.t, self.p, {"preset"}).speech_branch(seq)

    def test_selected_line_and_native_gait_after_stream_in(self):
        result = self.selected()
        self.assertEqual(result.live, [(12,"PollFalse",13,"Start")])
        self.assertEqual(result.on_start, [(8,"OnStart",14,"TransmitEvent")])
        from unittest.mock import patch
        with patch("BuildActPhases.presets", return_value={"preset"}):
            effects = {}
            groups = list(phase_groups(self.g, self.t, self.p, {"walk","phone","wait"}, effects=effects))
        ids = [f"{i+1:016x}" for i in range(len(self.t))]
        entities = {k:{} for k in ids}
        for e in self.edges:
            entity = entities[ids[e["fromID"]]]
            pins = entity.setdefault("events", {}).setdefault(e["fromPinName"], {})
            pins.setdefault(e["toPinName"], []).append(ids[e["toID"]])
        entries, live = [], []
        verify = editor("fixture", self.g, groups, entries, effects=effects, effect_bindings=live)(entities)
        verify(copy.deepcopy(entities))
        self.assertEqual(len(live), 1)
        self.assertEqual(entities[ids[8]]["events"]["OnStart"], {"TransmitEvent":[ids[14]]})
        self.assertEqual(entities[ids[15]]["events"]["EventReceived"], {"Set":[ids[16]]})
        phase = next(r for r in entries if r[10] == ids[8])
        self.assertIn(ids[8], entities[phase[7]]["inputCopying"]["WOCApply"]["Start"])
        relay = entities[live[0][2]]["inputCopying"]
        self.assertEqual(relay["WOCApply"]["Start"], [ids[13]])
        self.assertEqual(relay["Start"], {"Poll":[live[0][3]]})
        self.assertNotIn("PollFalse", entities[live[0][3]]["events"])
        self.assertEqual(len(groups[0][-1][-1][2]), 4)

    def test_optional_line_can_be_on_either_poll_outcome(self):
        self.edges[7]["fromPinName"], self.edges[8]["fromPinName"] = "PollTrue", "PollFalse"
        self.assertEqual(self.selected().live, [(12,"PollTrue",13,"Start")])

    def test_competing_actors_receivers_or_setters_are_rejected(self):
        for index, value in [(13,node(m_rActor=ref(5))), (16,node(m_rActor=ref(5))),
                             (14,node(m_Receivers=[ref(15),ref(6)])), (14,node(m_Receivers=[ref(15,2)]))]:
            old, self.p[index] = self.p[index], value
            self.assertIsNone(self.selected())
            self.p[index] = old
        for e in [connection(9,"OnActDone",16,"SetIActor"), connection(15,"EventReceived",10,"Poll"),
                  connection(16,"OnSet",10,"Poll"), connection(10,"OnTrue",13,"Start"),
                  connection(13,"Aborted",9,"Cancel")]:
            self.edges.append(e)
            self.assertIsNone(self.selected())
            self.edges.pop()

    def test_forwarded_or_payload_effect_is_not_replayed(self):
        self.edges[-1]["constantPinValue"]["$type"] = "bool"
        self.assertIsNone(self.selected())
        self.edges[-1]["constantPinValue"]["$type"] = "void"
        self.g["outputPinForwardings"].append(connection(15,"EventReceived",0,"Gameplay"))
        self.assertIsNone(self.selected())

    def test_preset_requires_same_zsetanimvariation_for_both_pins_and_actor(self):
        alias = dict(sAliasName="m_rActor",sPropertyName="m_rActor",entityID=1)
        graph = {"rootEntityIndex":0,"subEntities":[{"propertyAliases":[alias]},{}],
                 "inputPinForwardings":[connection(0,p,1,p) for p in ("Set","SetIActor")]}
        self.assertTrue(pure_preset(graph,[ENTITY,NATIVE_SETTER]))
        graph["inputPinForwardings"][0]["toID"] = 0
        self.assertFalse(pure_preset(graph,[ENTITY,NATIVE_SETTER]))
        graph["inputPinForwardings"][0]["toID"] = 1
        self.assertFalse(pure_preset(graph,[ENTITY,"unknown"]))
        alias["entityID"] = 0
        self.assertFalse(pure_preset(graph,[ENTITY,NATIVE_SETTER]))
