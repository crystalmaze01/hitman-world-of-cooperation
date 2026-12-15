"""Assert local 3.300 stock blueprint identities and links used by SharedUses.
Run against ResourceTool HM3 TBLU JSON files from the user's mounted game.
No game files are included in this repository.
"""
import json
import sys
from pathlib import Path


def check(folder, hash_id, ids, links):
    graph = json.loads((folder/(hash_id+'.TBLU.json')).read_bytes())
    for i, key in ids.items():
        if graph['subEntities'][i]['entityId'] != key:
            raise ValueError(f"{hash_id} index {i} changed")
    edges = {(link['fromID'], link['fromPinName'], link['toID'], link['toPinName'])
             for kind in ('pinConnections', 'inputPinForwardings', 'outputPinForwardings')
             for link in graph[kind]}
    for link in links:
        if link not in edges:
            raise ValueError(f"{hash_id} missing {link}")
    print(f"PASS {hash_id} local binding IDs {len(ids)}, authored links {len(links)}")


def main(folder):
    check(folder, '00921413D3DFE208',
          {54: 0x27c14270e0610b70, 18: 0xbb7d0c0866e9659d, 17: 0xce81c2d944b3e526, 34: 0x82f388b8dd858b36},
          [(13, 'OnEMP', 54, 'TurnOn'), (54, 'OnTurnOn', 12, 'In'), (12, 'Out', 77, 'StartTimer'),
           (12, 'Out', 18, 'SetTrue'), (77, 'OnMaxValueReached', 34, 'SetTrue'),
           (55, 'PollTrue', 17, 'SetTrue'), (69, 'OnActDone', 38, 'In'), (38, 'Out', 18, 'SetFalse')])
    check(folder, '00398A3D046FC377',
          {11: 0x50b8c8f323f42846, 32: 0x34a40c56ebe47d14},
          [(11, 'Started', 32, 'SetFalse'), (11, 'Completed', 27, 'Poll'),
           (27, 'PollTrue', 32, 'SetTrue'), (41, 'TurnOn', 17, 'In'), (17, 'Out', 41, 'OnTurnOn')])
    check(folder, '000E928E53E30046',
          {2: 0xf736cbc06c26e4f6, 3: 0xafdccb3ff92ae738, 9: 0x78a345f267f4f818},
          [(9, 'UseItem', 7, 'In'), (7, 'Out02', 3, 'SetItem'), (9, 'ClearPoison', 8, 'ForceClear'),
           (2, 'ItemUsed', 3, 'SetItem'), (2, 'PoisonedA', 3, 'PoisonedA'),
           (3, 'Poisoned', 9, 'HasBeenPoisoned')])
    check(folder, '00DD196200716554',
          {24: 0xb3e403dff6a8789e, 49: 0x16a16b3660e2bc3e, 10: 0x55fa7342b513f464, 56: 0xe820b0cf22f16a68},
          [(24, 'ItemUsed', 40, 'SetItem'), (24, 'Completed', 40, 'ConsumeFromInventory'),
           (24, 'ItemUsed', 57, 'ItemUsed'), (49, 'ItemUsed', 57, 'ItemUsed'),
           (24, 'AnimEvent_Generic00', 57, 'PoisonedA'), (24, 'Started', 10, 'SetFalse'),
           (49, 'Started', 10, 'SetFalse'), (9, 'Out', 56, 'SetFalse'),
           (57, 'ClearPoison', 10, 'SetTrue'), (57, 'ClearPoison', 56, 'SetTrue')])
    # Only this observed normal branch has the paired selection and debit.
    check(folder, '00DD196200716554', {40: 0x4256447be6185720},
          [(24, 'ItemUsed', 40, 'SetItem'), (24, 'Completed', 40, 'ConsumeFromInventory')])
    check(folder, '00D0EF84D1B259B8', {7: 0xcecae89ca8ed07f6, 8: 0x5fe808290acbf3d2},
          [(8, 'ConsumeFromInventory', 7, 'ConsumeFromInventory'), (8, 'SetItem', 7, 'SetItem')])
    check(folder, '00EC8C04EF5DE3B2', {2: 0x82dab4fe32443300},
          [(0, 'OnTrue', 2, 'SetTrue'), (2, 'OnTrue', 18, 'Poisoned'), (18, 'ClearPoison', 2, 'SetFalse')])


if __name__ == '__main__':
    main(Path(sys.argv[1]))
