import unittest

from CheckNativeStarts import start_children


class NativeStarts(unittest.TestCase):
    def setUp(self):
        self.graph = {"rootEntityIndex": 0, "subEntities": [{"entityId": 10}, {"entityId": 20}],
                      "outputPinForwardings": [{"fromID": 1, "toID": 0, "fromPinName": "OnStart",
                                                "toPinName": "OnStart", "constantPinValue": {"$type": "void"}}]}
        self.types = ["wrapper", "actor"]

    def test_selects_an_authored_child_and_ignores_unrelated_pins(self):
        self.graph["outputPinForwardings"].append(dict(self.graph["outputPinForwardings"][0], toPinName="OnReached"))
        self.assertEqual(start_children(self.graph, self.types), [("0000000000000014", "actor")])

    def test_rejects_relabelled_payload_or_external_child(self):
        edge = self.graph["outputPinForwardings"][0]
        for changes in ({"fromPinName": "Start"}, {"fromID": -1}, {"constantPinValue": {"$type": "bool"}}):
            with self.subTest(changes=changes):
                self.graph["outputPinForwardings"] = [dict(edge, **changes)]
                with self.assertRaises(ValueError):
                    start_children(self.graph, self.types)

    def test_duplicate_forwarding_cannot_count_as_two_accepted_acts(self):
        self.graph["outputPinForwardings"] *= 2
        with self.assertRaises(ValueError):
            start_children(self.graph, self.types)


if __name__ == "__main__":
    unittest.main()
