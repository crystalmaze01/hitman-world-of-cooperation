"""Regression cases for selecting and packaging native single-player stage conditions."""
import copy
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from BuildStageConditions import HERO, stage_slots


def ref(i, scene=-1):
    return {"entityIndex": i, "externalSceneIndex": scene, "exposedEntity": ""}


def node(**fields):
    return {"propertyValues": [{"nPropertyID": key, "value": {"$val": value}} for key,value in fields.items()],
            "postInitPropertyValues": []}


class StageConditions(unittest.TestCase):
    def setUp(self):
        self.types = ["00939D39DF66B769", HERO, "profession", "controller"]
        self.parts = [node(Completed=[ref(1)], UnlockConditions=[ref(3)]),
                      node(m_rRequirements=ref(2), m_bUseInventory=True, m_eEvaluation="ANY"),
                      node(), node()]

    def selected(self):
        return list(stage_slots({}, self.types, self.parts).values())

    def test_inventory_and_unlock_are_independent(self):
        before = copy.deepcopy(self.parts)
        self.assertEqual(self.selected(), [[0]])
        self.assertEqual(before, self.parts)

    def test_mixed_participants_cannot_split_a_condition(self):
        self.parts[0] = node(Completed=[ref(1),ref(3)])
        self.assertEqual(self.selected(), [])

    def test_skip_negative_or_vacuously_true_requirements(self):
        for evaluation in ("NONE","ANY_TRUE_IF_NO_REQS"):
            self.parts[1] = node(m_rRequirements=ref(2), m_eEvaluation=evaluation)
            self.assertEqual(self.selected(), [])
        self.parts[0] = node(Completed=[ref(1)], CompletedEvaluation="NONE")
        self.parts[1] = node(m_rRequirements=ref(2))
        self.assertEqual(self.selected(), [])

    def test_skip_failure_and_disabled_instances(self):
        for field in ("m_aFailedStages", "m_aDisabledStages"):
            self.parts[3] = node(**{field:[ref(0)]})
            self.assertEqual(self.selected(), [])

    def test_require_exact_local_native_condition(self):
        self.parts[1] = node(m_rRequirements=ref(2,1))
        self.assertEqual(self.selected(), [])
        self.parts[1] = node(m_rRequirements=ref(2))
        self.types[1] = "spatial-condition"
        self.assertEqual(self.selected(), [])

    def test_skip_ambiguous_stage_owner(self):
        self.types.append(self.types[0])
        self.parts.append(self.parts[0])
        self.assertEqual(self.selected(), [])


if __name__ == "__main__":
    unittest.main()
