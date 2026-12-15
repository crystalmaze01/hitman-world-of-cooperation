from unittest import TestCase
from BuildActorKeywords import KEYWORD, ROLE, PROXY, holder_label, links


def ref(i):
    return {"entityIndex": i, "externalSceneIndex": -1}


def edge(i, j, source, target):
    return {"fromID": i, "toID": j, "fromPinName": source, "toPinName": target,
            "constantPinValue": {"$type": "void"}}


class KeywordTests(TestCase):
    def setUp(self):
        self.graph = {"pinConnections": [edge(0, 1, "Keyword", "AddKeyword")]}
        self.types = [KEYWORD, PROXY, "actor", ROLE, "helper"]
        self.settings = [{"m_sKeyword": "Role A"}, {"m_rActor": ref(2)}, {}, {"m_aActors": [ref(2)]}, {}]

    def read(self):
        return list(links(self.graph, self.types, self.settings, {"helper": "indirect"}))[0]

    def role(self):
        self.settings[1] = {}
        self.graph["pinConnections"].append(edge(3, 1, "OnIActorChanged", "SetIActor"))

    def test_reverse(self):
        self.assertEqual(self.read()[2:], (2, None, "Role A", "AddKeyword"))
        self.graph["pinConnections"][0]["toPinName"] = "RemoveKeyword"
        self.assertEqual(self.read()[2:], (2, None, "Role A", "RemoveKeyword"))

    def test_live_candidate(self):
        self.role()
        self.assertEqual(self.read()[2:4], (2, 3))
        self.settings[3]["m_aActors"].append(ref(4))
        self.assertIsNone(self.read()[2])

    def test_contradictory_owner(self):
        self.role()
        self.settings[1] = {"m_rActor": ref(2)}
        self.assertIsNone(self.read()[2])
        self.settings[1] = {}
        self.graph["inputPinForwardings"] = [edge(3, 1, "OnIActorChanged", "SetIActor")]
        self.assertIsNone(self.read()[2])

    def test_forwarded_keyword_and_unknown_inputs(self):
        self.settings[0] = {"m_rHolder": ref(4)}
        self.assertEqual(self.read()[4], "indirect")
        self.settings[0]["m_sKeyword"] = "second"
        self.assertIsNone(self.read()[2])
        self.graph["pinConnections"][0]["fromPinName"] = "Keyword2"
        self.assertIsNone(self.read()[2])

    def test_empty_external_and_constant(self):
        self.settings[1]["m_rActor"]["externalSceneIndex"] = 0
        self.assertIsNone(self.read()[2])
        self.settings[1]["m_rActor"] = ref(2)
        self.settings[0]["m_sKeyword"] = ""
        self.assertIsNone(self.read()[2])
        self.settings[0]["m_sKeyword"] = "ok"
        self.graph["pinConnections"][0]["constantPinValue"]["$type"] = "int32"
        self.assertIsNone(self.read()[2])

    def test_holder_helper_has_single_unambiguous_writer(self):
        graph = {"rootEntityIndex": 0}
        types = ["0031B66C16E8815D", KEYWORD]
        settings = [{}, {"m_rHolder": ref(0), "m_sKeyword": "test"}]
        self.assertEqual(holder_label(graph, types, settings), "test")
        graph["inputPinForwardings"] = [edge(0, 1, "signal", "Keyword")]
        self.assertIsNone(holder_label(graph, types, settings))


    def test_dependency_cycles_preserve_each_mount(self):
        import struct
        from KeywordCoverage import closure
        def links(*refs):
            return b"".join(struct.pack("<Q", item) for item in refs)
        families = {0: {1: ("base", links(2, 4)), 2: ("base", links(1, 3)),
                        3: ("base", links()), 4: ("base", links(5))},
                    1: {3: ("variant", links())}}
        paths = closure(families, {3, 5})
        self.assertEqual(paths[1], {(3, "base"), (3, "variant")})
        self.assertEqual(paths[2], paths[1])
        self.assertFalse(paths.get(4))
        self.assertNotIn(5, paths)
