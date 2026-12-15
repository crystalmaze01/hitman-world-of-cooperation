import unittest

from BuildInteractionRoutes import CONTROL, PLAIN, SWITCH, TOOL, contract


def link(i):
    return {"entityIndex": i, "externalSceneIndex": -1, "exposedEntity": ""}


def pin(i, src, j, dest="SetTrue"):
    return {"fromID": i, "fromPinName": src, "toID": j, "toPinName": dest, "constantPinValue": {"$type": "void"}}


class InteractionRoutes(unittest.TestCase):
    def setUp(self):
        self.types = [PLAIN, PLAIN, PLAIN, CONTROL, SWITCH, TOOL, "audio"]
        self.settings = [{}, {}, {}, {"m_States": [link(0), link(1), link(2)]}, {}, {}, {}]
        self.pins = [pin(4, "OnTurnOn", 1), pin(4, "OnTurnOff", 0)]

    def rows(self):
        return contract({"pinConnections": self.pins}, self.types, self.settings, 3)[1]

    def test_paired_toggle(self):
        self.assertEqual({row[2:4] for row in self.rows()}, {(0, 1), (1, 0)})

    def test_tool_has_its_own_predecessor_and_forwarders(self):
        self.pins[1:] = [pin(5, "OnInteractionAnimEvent", 1), pin(5, "RH_Place", 1)]
        self.settings[4]["VisibilityConditions"] = [link(0), link(6)]
        self.settings[5]["UsabilityConditions"] = [link(2)]
        self.assertEqual({(r[2], r[6]) for r in self.rows()}, {(0, "Out"), (2, "AnimEvent_Generic00"), (2, "RH_Place")})

    def test_no_guessing_from_ambiguous_visibility(self):
        self.pins.pop()
        self.assertFalse(self.rows())
        self.settings[4]["VisibilityConditions"] = [link(0), link(2)]
        self.assertFalse(self.rows())

    def test_refuse_timers_nested_routes_and_conflicting_outputs(self):
        for extra in [pin(2, "OnTrue", 6, "Start"), pin(4, "OnTurnOn", 0), pin(4, "OnTurnOff", 5)]:
            self.pins.append(extra)
            self.assertFalse(self.rows())
            self.pins.pop()
        self.settings[3]["m_rEnableCondition"] = link(0)
        self.assertFalse(self.rows())

    def test_refuse_conditional_or_damaged_members(self):
        self.types[0] = "not a plain state"
        self.assertFalse(self.rows())
        self.types[0] = PLAIN
        self.settings[3]["m_States"][0] = link(1)
        self.assertFalse(self.rows())

    def test_audio_completion_must_return_to_actual_prior_member(self):
        self.pins.extend([pin(1, "OnTrue", 6, "Start_Audio"), pin(6, "Audio_Ended", 0)])
        self.assertEqual([r[2:4] for r in self.rows() if r[-1]], [(0, 1)])
        self.pins[-1]["toID"] = 2
        self.assertFalse(any(r[-1] for r in self.rows()))
