import unittest

from CheckActionBoundaries import describe


def graph(*edges):
    return {"inputPinForwardings": [], "outputPinForwardings": [],
            "pinConnections": [dict(fromID=a, fromPinName=b, toID=c, toPinName=d)
                               for a, b, c, d in edges]}


class ActionBoundaryTests(unittest.TestCase):
    def test_selection_is_not_consumption(self):
        actions, _ = describe(graph((7, "Started", 1, "SetFalse"),
                                    (7, "ItemUsed", 6, "SetItem"),
                                    (7, "Completed", 9, "ConsumeFromInventory"),
                                    (14, "Completed", 6, "ConsumeFromInventory"),
                                    (3, "Out", 7, "Interrupt")))
        self.assertEqual(actions, [(7, 1, False, True)])

    def test_timer_requires_the_same_running_bit(self):
        _, timers = describe(graph((77, "StartTimer", 74, "SetTrue"),
                                   (77, "StopTimer", 75, "SetFalse")))
        self.assertFalse(timers)

    def test_timer_output_and_input_are_distinct(self):
        edges = graph((77, "StartTimer", 74, "SetTrue"),
                      (77, "StopTimer", 74, "SetFalse"),
                      (77, "NormalizedTemperatureValue", 4, "SetValue"),
                      (77, "OnMaxValueReached", 3, "SetTrue"))
        self.assertEqual(describe(edges)[1], [(77, 74, True, True, False)])
        edges["inputPinForwardings"] = graph((1, "Forward", 77, "SetProgress"))["pinConnections"]
        self.assertEqual(describe(edges)[1], [(77, 74, True, True, True)])


if __name__ == "__main__":
    unittest.main()
