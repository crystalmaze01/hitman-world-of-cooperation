"""Verify that only an unambiguous placed actor and its route can own a distance gate."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0,str(Path(__file__).resolve().parent))
from BuildApproachConditions import PLAIN, CONTROL, DISTANCE, DRAMA, OPERATION, ROLE, SPATIAL, STATE_GET, criteria
from TestStageConditions import ref, node


class ApproachConditions(unittest.TestCase):
    def setUp(self):
        # The two distance predicates use the same actor and act and have
        # different consumers. The extra boolean represents a mission prerequisite.
        self.types = [CONTROL, PLAIN, STATE_GET, DRAMA, "act", ROLE, "actor", SPATIAL,
                      DISTANCE, DISTANCE, OPERATION, OPERATION, "other flag", PLAIN]
        self.parts = [node(m_States=[ref(1),ref(13)]), node(), node(m_rState=ref(1)),
                      node(m_EnableConditions=[ref(2)]), node(m_pActor=ref(5), m_aApproachPath=[ref(7)]),
                      node(m_aActors=[ref(6)]), node(), node(),
                      node(m_rActBehavior=ref(4), m_fConditionValidDistance=4.0),
                      node(m_rActBehavior=ref(4), m_fConditionValidDistance=5.0),
                      node(m_aValues=[ref(8)]), node(m_aValues=[ref(12),ref(9)])]
        self.parts.extend((node(),node()))
        self.graph = {"subEntities": [{"logicalParent": ref(3 if i==4 else -1)} for i in range(len(self.types))]}

    def selected(self):
        return list(criteria(self.graph,self.types,self.parts))

    def test_same_actor_does_not_merge_thresholds(self):
        self.assertEqual(self.selected(), [(8,4,5,6,0,1,[10],[7]),(9,4,5,6,0,1,[11],[7])])

    def test_orientation_waypoint_and_empty_authored_path(self):
        self.types[7] = "006935F3470B864A"
        self.assertEqual(len(self.selected()),2)
        self.parts[4] = node(m_pActor=ref(5))
        self.assertEqual(self.selected()[0][-1],[])

    def test_ignore_unresolved_path_or_external_role(self):
        self.types[7] = "unknown waypoint"
        self.assertEqual(self.selected(),[])
        self.types[7] = SPATIAL
        self.parts[5] = node(m_aActors=[ref(6,1)])
        self.assertEqual(self.selected(),[])

    def test_ambiguous_performer_or_controller_is_local(self):
        self.parts[5] = node(m_aActors=[ref(6),ref(12)])
        self.assertEqual(self.selected(),[])
        self.parts[5] = node(m_aActors=[ref(6)])
        self.types[12] = CONTROL
        self.parts[12] = node(m_States=[ref(1)])
        self.assertEqual(self.selected(),[])

    def test_reject_incomplete_or_cyclic_controller_hierarchy(self):
        self.parts[0]=node(m_States=[ref(1)])
        self.assertEqual(self.selected(),[])
        self.parts[0]=node(m_States=[ref(1),ref(13)],m_rEnableCondition=ref(13))
        self.assertEqual(self.selected(),[])
        self.parts[0]=node(m_States=[ref(1),ref(13)],m_rEnableCondition=ref(10))
        self.assertEqual(self.selected(),[])

    def test_cycle_and_unscoped_drama_are_local(self):
        self.graph["subEntities"][4]["logicalParent"] = ref(4)
        self.assertEqual(self.selected(),[])
        self.graph["subEntities"][4]["logicalParent"] = ref(3)
        self.parts[3] = node(m_EnableConditions=[ref(2),ref(12)])
        self.assertEqual(self.selected(),[])


if __name__=="__main__":
    unittest.main()
