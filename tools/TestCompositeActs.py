"""Verify native branch selection and preservation of authored mission outputs."""
from copy import deepcopy
import unittest

from BuildActPhases import editor
from BuildCompositeActs import APPLY, BEHAVIOR, MODE, MODE_ID, REQUEST, patch_wrapper, shape
from TestActPhases import connection


class CompositeActs(unittest.TestCase):
    def setUp(self):
        self.graph = {
            "rootEntityIndex": 0,
            "subEntities": [{"propertyAliases": [
                {"sAliasName": "m_pActor", "sPropertyName": "m_pActor", "entityID": i}
                for i in (1, 2)]}, {}, {}],
            "inputPinForwardings": [connection(0, "Start", 1, "Start")],
            "outputPinForwardings": [connection(i, pin, 0, pin)
                                     for i in (1, 2) for pin in ("OnStart", "OnActTimeout")]
                                    + [connection(1, "OnNoItem", 0, "OnNoItem")],
            "pinConnections": [connection(1, "OnNoItem", 2, "Start")],
        }
        self.types = ["wrapper", "drink", BEHAVIOR]
        self.readable = {"drink", BEHAVIOR}

    def test_selects_two_native_actions_for_one_performer(self):
        self.assertEqual(shape(self.graph, self.types, self.readable), (1, 2))

    def test_rejects_independent_input_or_unreadable_alternative(self):
        self.assertIsNone(shape(self.graph, self.types, {"drink"}))
        self.graph["pinConnections"].append(connection(0, "Released", 2, "Start"))
        self.assertIsNone(shape(self.graph, self.types, self.readable))

    def test_rejects_actor_mismatch_and_payload(self):
        bad = deepcopy(self.graph)
        bad["subEntities"][0]["propertyAliases"].pop()
        self.assertIsNone(shape(bad, self.types, self.readable))
        self.graph["pinConnections"][0]["constantPinValue"]["$type"] = "bool"
        self.assertIsNone(shape(self.graph, self.types, self.readable))

    def test_one_child_guard_keeps_its_stock_state(self):
        guard = self.graph
        guard["subEntities"][0]["propertyAliases"] = guard["subEntities"][0]["propertyAliases"][:1]
        guard["outputPinForwardings"] = guard["outputPinForwardings"][:2]
        guard["pinConnections"].clear()
        self.types[1] = BEHAVIOR
        self.assertEqual(shape(guard, self.types, self.readable), (1, None))

    def test_only_internal_fallback_is_gated(self):
        original_forward = {"OnNoItem": {"OnNoItem": ["root"]}}
        graph = {"root": {"inputCopying": {"Start": {"Start": ["primary"]}}},
                 "primary": {"events": {"OnNoItem": {"Start": ["fallback"]}},
                             "outputCopying": deepcopy(original_forward)}, "fallback": {}}
        verify = patch_wrapper("wrapper", "root", "primary", "fallback", "mode", "poll")(graph)
        verify(deepcopy(graph))
        self.assertEqual(graph["primary"]["outputCopying"], original_forward)
        self.assertTrue(graph["mode"]["properties"]["m_bValue"]["value"])
        self.assertEqual(graph["poll"]["events"], {"PollTrue": {"Start": ["fallback"]}})
        self.assertEqual(graph["poll"]["outputCopying"], {"PollFalse": {REQUEST: ["root"]}})
        self.assertEqual(graph["root"]["inputCopying"][APPLY], {"Start": ["fallback"]})
        self.assertEqual(graph["root"]["propertyAliases"][MODE][0]["originalEntity"], "poll")

    def test_bound_instance_uses_group_mode_and_distinct_state_for_each_child(self):
        ids=[f"{i+1:016x}" for i in range(7)]
        graph={"rootEntityIndex":0,"subEntities":[{"entityId": i+1} for i in range(7)]}
        entities={k:{} for k in ids}
        entities[ids[2]]["events"]={"OnStart":{"Start":[ids[5]]}}
        entities[ids[5]]["events"]={"OnNoItem":{"Done":[ids[2]]},"OnActTimeout":{"Done":[ids[2]]}}
        slots=[(5,"Start",[(2,"OnStart","events",True)]),
               (2,"Done",[(5,"OnActTimeout","events",True),(5,"OnNoItem","events",True)])]
        bindings=[]
        verify=editor("mission",graph,[(1,2,0,3,4,slots)],bindings,
                      {5:("primary","fallback","poll")})(entities)
        verify(deepcopy(entities))
        normal, fallback, terminal=bindings
        self.assertEqual((normal[11],fallback[11]),("primary","fallback"))
        self.assertEqual(entities[ids[5]]["properties"][MODE_ID]["value"],normal[1])
        self.assertEqual(entities[ids[5]]["events"]["OnNoItem"],{"Done":[terminal[7]]})
        self.assertEqual(entities[ids[5]]["events"][REQUEST],{APPLY:[fallback[7]]})
        self.assertEqual(entities[fallback[7]]["inputCopying"]["WOCApply"][APPLY],[ids[5]])
        self.assertEqual(len({entry[7] for entry in bindings}),3)


if __name__=="__main__":
    unittest.main()
