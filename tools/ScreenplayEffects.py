"""Recognize screenplay branches with a separately authored, live speech choice."""
from collections import defaultdict
from typing import NamedTuple
from CheckActSequences import fields, local

BOOL_POLL = "0085207B57EE4AB7"
SPEAK = "001782DC89EA0A62"
TRANSMIT = "00D0C8225E1446A4"


RECEIVER = "007F6886E3D137A1"


class BranchEffects(NamedTuple):
    live: list
    on_start: list


class EffectGraph:
    def __init__(self, graph, types, parts, presets):
        self.parts = parts
        self.presets = presets
        self.types = types
        self.out = defaultdict(list)
        self.incoming = defaultdict(list)
        self.parents = [local(n["logicalParent"], len(types)) for n in graph["subEntities"]]
        for table in ("pinConnections", "outputPinForwardings", "inputPinForwardings"):
            for e in graph.get(table, []):
                edge = (e["fromID"], e["fromPinName"], e["toID"], e["toPinName"])
                plain = table == "pinConnections" and e["constantPinValue"]["$type"] == "void"
                if table != "inputPinForwardings":
                    self.out[edge[0]].append((edge, plain))
                if table != "outputPinForwardings":
                    self.incoming[edge[2],edge[3]].append((edge, plain))

    def actor(self, entity):
        return local(fields(self.parts[entity]).get("m_rActor"), len(self.types))

    def sets_actor_variation(self, transmitter, actor):
        receivers = fields(self.parts[transmitter]).get("m_Receivers", [])
        if len(receivers) != 1 or self.out[transmitter]:
            return False
        receiver = local(receivers[0], len(self.types))
        if receiver is None or self.types[receiver] != RECEIVER or len(self.out[receiver]) != 1:
            return False
        (_, pin, dest, entry), plain = self.out[receiver][0]
        if not (plain and (pin, entry) == ("EventReceived", "Set") and 0 <= dest < len(self.types)):
            return False
        return (self.types[dest] in self.presets and self.actor(dest) == actor and
                not self.incoming[dest, "SetIActor"] and not self.out[dest])

    def speech_branch(self, seq):
        if seq.ending != "screenplay done":
            return None
        links = set(seq.transitions)
        effects = []
        polls = []
        # Every outgoing wire matters, including a separate animation cue. Only
        # the known native operations below have an authority/playback contract.
        for source in (seq.screen, *seq.acts):
            for edge, plain in self.out[source]:
                if edge in links and plain:
                    continue
                a, pin, dest, entry = edge
                if not plain or not 0 <= dest < len(self.types) or self.parents[dest] != seq.drama:
                    return None
                if a in seq.acts and pin == "OnStart" and entry == "TransmitEvent" and self.types[dest] == TRANSMIT:
                    if not self.sets_actor_variation(dest, seq.actor):
                        return None
                    effects.append(edge)
                elif (a,pin) == seq.transitions[-1][:2] and self.types[dest] == BOOL_POLL and entry == "Poll":
                    polls.append(edge)
                else:
                    return None
        if len(polls) != 1:
            return None
        origin = polls[0]
        poll = origin[2]
        if self.incoming[poll,"Poll"] != [(origin, True)]:
            return None
        choices = self.out[poll]
        if len(choices) != 2 or not all(plain for _, plain in choices):
            return None
        finish = [(edge, plain) for edge,plain in choices if edge[2:] == (seq.screen,"Done")]
        talk = [edge for edge,plain in choices if edge[3] == "Start" and 0 <= edge[2] < len(self.types)
                and self.types[edge[2]] == SPEAK and self.parents[edge[2]] == seq.drama]
        if len(finish) != 1 or len(talk) != 1 or {finish[0][0][1], talk[0][1]} != {"PollTrue","PollFalse"}:
            return None
        line = talk[0][2]
        if self.actor(line) != seq.actor or self.incoming[line,"Start"] != [(talk[0], True)]:
            return None
        ends = [((line, pin, seq.screen, "Done"), True) for pin in ("Completed","Aborted")]
        if sorted(self.out[line]) != sorted(ends):
            return None
        if sorted(self.incoming[seq.screen,"Done"]) != sorted(ends + finish + [(seq.transitions[-1], True)]):
            return None
        return BranchEffects(talk, effects)
