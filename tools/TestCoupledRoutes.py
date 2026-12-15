"""Synthetic StateControl, State_Set and Drama graph. No game files required."""
import unittest
from CheckCoupledRoutes import bindings, CONTROL, PLAIN, CONDITIONAL, STATE_GET, STATE_SET, DRAMA


def field(name, value):
    return {"nPropertyID": name, "value": {"$val": value}}


def ref(i):
    return {"entityIndex": i, "externalSceneIndex": -1}


def edge(i,j,pin="OnDone"):
    return {"fromID":i,"toID":j,"fromPinName":pin,"toPinName":"SetTrue",
            "constantPinValue":{"$type":"void"}}


class CoupledRoutes(unittest.TestCase):
    def setUp(self):
        self.types=["ROOT",DRAMA,STATE_SET,STATE_SET,CONTROL,PLAIN,CONDITIONAL,
                    CONTROL,PLAIN,PLAIN,CONTROL,PLAIN,PLAIN,STATE_GET,"ENTRY","OTHER"]
        self.parts=[{"propertyValues":[],"postInitPropertyValues":[]} for _ in self.types]
        self.graph={"rootEntityIndex":0,"subEntities":[{"entityId":i+1} for i in range(len(self.types))],
                    "pinConnections":[edge(1,2),edge(1,3),edge(14,9,"Go"),edge(1,15)]}
        for i in (4,7,10):
            self.add(i,"m_States",[ref(i+1),ref(i+2)])
        for i,j in [(2,6),(3,12),(6,5),(13,11)]:
            self.add(i,"m_rState",ref(j))
        self.add(10,"m_rEnableCondition",ref(9))
        self.add(1,"m_EnableConditions",[ref(13)])

    def add(self,i,prop,value):
        self.parts[i]["propertyValues"].append(field(prop,value))

    def result(self):
        return list(bindings(self.graph,self.types,self.parts))

    def test_order_and_unrelated_bool(self):
        self.graph["pinConnections"].reverse()
        self.assertEqual(self.result(),[tuple(range(1,14))])

    def test_second_writer(self):
        self.graph["pinConnections"].append(edge(14,2))
        self.assertFalse(self.result())

    def test_cannot_infer_from_outfit_or_other_pin(self):
        self.graph["pinConnections"][0]["fromPinName"]="OnStart"
        self.assertFalse(self.result())

    def test_prior_is_in_another_controller(self):
        self.add(6,"m_rState",ref(11))
        self.assertFalse(self.result())

    def test_external_gate(self):
        self.add(10,"m_rEnableCondition",dict(ref(9),externalSceneIndex=0))
        self.assertFalse(self.result())

    def test_duplicate_identity(self):
        self.graph["subEntities"][8]["entityId"]=7
        self.assertFalse(self.result())

    def test_repeated_gate(self):
        self.graph["pinConnections"].append(edge(15,9,"Again"))
        self.assertFalse(self.result())

    def test_missing_enable_read(self):
        self.types[13]="unresolved"
        self.assertFalse(self.result())


if __name__=="__main__":
    unittest.main()