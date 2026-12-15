"""Read local TBLU exports to distinguish selection, commit and timer feedback.

No game asset payload is written. A direct edge is evidence of a declared
signal path only. It cannot prove the runtime order or rule out hidden pins.
"""
import json
from pathlib import Path
import sys


def describe(graph):
    links = set()
    for kind in ("pinConnections", "inputPinForwardings", "outputPinForwardings"):
        for edge in graph[kind]:
            links.add((edge["fromID"], edge["fromPinName"], edge["toID"], edge["toPinName"]))
    actions, timers = [], []
    for source, output, target, entry in sorted(links):
        if output == "Started" and entry == "SetFalse":
            destinations = {t for s, pin, t, name in links
                            if s == source and pin == "ItemUsed" and name == "SetItem"}
            if not destinations:
                continue
            consumed = any((source, "Completed", item, "ConsumeFromInventory") in links
                           for item in destinations)
            direct_cancel = any(t == source and name in {"Cancel", "Interrupt", "Abort"}
                                for _, _, t, name in links)
            actions.append((source, target, consumed, direct_cancel))
        if output == "StartTimer" and entry == "SetTrue" and (source, "StopTimer", target, "SetFalse") in links:
            meter = any(s == source and p == "NormalizedTemperatureValue" and q == "SetValue"
                        for s, p, _, q in links)
            terminal = any(s == source and p == "OnMaxValueReached" and q == "SetTrue"
                           for s, p, _, q in links)
            seek = any(t == source and q in {"Seek", "SetTime", "SetProgress", "SetNormalizedTime"}
                       for _, _, t, q in links)
            timers.append((source, target, meter, terminal, seek))
    return actions, timers


def check(directory):
    expected = {
        "00DD196200716554": ([(24, 10, True, False), (49, 10, False, False)], []),
        "0043E8E5D339DE95": ([(7, 1, True, False), (14, 1, True, False)], []),
        "00921413D3DFE208": ([], [(77, 74, True, True, False)]),
    }
    found = set()
    for path in sorted(directory.glob("*.TBLU.json")):
        name = path.name.split(".")[0]
        actions, timers = describe(json.loads(path.read_bytes()))
        if name in expected:
            if (actions, timers) != expected[name]:
                raise ValueError(f"{name} changed, review before adapting. {actions=} {timers=}")
            found.add(name)
        for node, gate, consumption, cancel in actions:
            print(f"{name} action={node} prompt={gate} direct_consumption={int(consumption)} direct_cancel={int(cancel)}")
        for node, running, output, terminal, seek in timers:
            print(f"{name} timer={node} running={running} normalized_output={int(output)} terminal={int(terminal)} direct_seek={int(seek)}")
    if found != set(expected):
        raise ValueError(f"Missing fixtures {sorted(set(expected) - found)}")
    print("PASS action boundaries, two interaction layouts and one timer")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
