"""Check actor-scoped selection, authored order and standalone native control."""
import copy
import unittest

import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))

from BuildActorVariations import editor, groups
from TestActPhases import connection
from TestStageConditions import node, ref


class ActorVariations(unittest.TestCase):
    def setUp(self):
        self.types = ["root", "actor", "actor", "walk", "normal", "walk", "other"]
        self.parts = [node(), node(), node(), node(m_rActor=ref(1)),
                      node(m_rActor=ref(1)), node(m_rActor=ref(2)), node()]
        self.graph = dict(rootEntityIndex=0, subEntities=[
            dict(entityId=i+10, propertyAliases=[]) for i in range(len(self.parts))
        ], pinConnections=[connection(0, "Enter", i, "Set") for i in (3, 5, 6)] +
                          [connection(0, "Leave", 4, "Set")], inputPinForwardings=[])
        self.ids = [f"{i+10:016x}" for i in range(len(self.parts))]

    def selection(self):
        return groups(self.graph, self.types, self.parts, {"walk", "normal"}, {"mixed"})

    def test_scopes_retarget_and_payload_to_affected_actor(self):
        self.assertEqual(set(self.selection()), {1, 2})
        for edge in (connection(0, "SelectActor", 4, "SetIActor"), connection(0, "Typed", 4, "Set")):
            table = self.graph["inputPinForwardings"]
            if edge["toPinName"] == "Set":
                edge["constantPinValue"]["$type"] = "bool"
            table.append(edge)
            self.assertEqual(set(self.selection()), {2})
            table.clear()

    def test_mixed_or_public_actor_reference_keeps_native_control(self):
        self.types[4] = "mixed"
        self.assertEqual(set(self.selection()), {2})
        self.types[4] = "normal"
        self.graph["subEntities"][0]["propertyAliases"] = [{"sPropertyName":"m_rActor", "entityID":3}]
        self.assertEqual(set(self.selection()), {2})

    def test_external_reference_does_not_bind_same_local_slot(self):
        self.parts[5] = node(m_rActor=ref(2, 0))
        self.assertEqual(set(self.selection()), {1})

    def test_native_fanout_order_and_independent_mode(self):
        ids = self.ids
        entities = {i:{} for i in ids}
        entities[ids[0]]["events"] = {"Enter":{"Set":[ids[i] for i in (3, 5, 6)]},
                                      "Leave":{"Set":[ids[4]]}}
        bindings = []
        verify = editor("0000000000000010", self.graph, self.selection(), bindings)(entities)
        verify(copy.deepcopy(entities))
        rows = {r[3]:r for r in bindings}
        first, normal, other = (rows[ids[i]] for i in (3, 4, 5))
        self.assertEqual(first[1], normal[1])
        self.assertNotEqual(first[1], other[1])
        bus, = entities[ids[0]]["events"]["Enter"]["Set"]
        self.assertEqual(entities[bus]["inputCopying"]["Set"]["Set"], [first[6], other[6], ids[6]])
        for _, mode, _, target, mark, poll, relay in bindings:
            self.assertTrue(entities[mode]["properties"]["m_bValue"]["value"])
            self.assertFalse(entities[mark]["properties"]["m_bValue"]["value"])
            self.assertEqual(entities[relay]["inputCopying"]["Set"], {"Poll":[poll]})
            self.assertEqual(entities[poll]["properties"]["m_rValueEntity"]["value"], mode)
            self.assertEqual(entities[poll]["events"], {"PollTrue":{"WOCApply":[relay]}})
            effect = entities[relay]["inputCopying"]["WOCApply"]
            self.assertEqual(effect["Set"], [target])
            self.assertEqual(effect["SetTrue"], [mark])
            self.assertEqual(set(effect.get("SetFalse", [])), {r[4] for r in bindings if r[1]==mode and r[4]!=mark})


if __name__ == "__main__":
    unittest.main()
