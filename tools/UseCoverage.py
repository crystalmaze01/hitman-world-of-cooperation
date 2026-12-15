"""Produce a scope-separated matrix. A simulated pass cannot verify native play."""
import csv
import json
from pathlib import Path
import sys


def report(folder):
    data = json.loads((folder/'missions.json').read_text(encoding="utf-8"))
    results = [line.split('\t') for line in (folder/'mission-route-exit.tsv').read_text(encoding='utf-8').splitlines()]
    missions = list(data['missions'])
    missions.extend(dict(contract=m['id'], scene=m['scene'], type='installed root',
                         location='', missing_resources=[], scene_resource_present=True)
                    for m in data['unlisted_scene_roots'])
    if len(missions) != len(results):
        raise ValueError('Inventory and harness descriptor counts differ')
    blocked = 0
    with (folder/'interaction-matrix.tsv').open('w', encoding='utf-8', newline='') as dst:
        writer = csv.writer(dst, delimiter='\t', lineterminator='\n')
        writer.writerow(['location', 'mission', 'mode', 'scene', 'subsystem', 'mechanic',
                         'implementation', 'live_result', 'route_exit_simulation'])
        for m, (identifier, result) in zip(missions, results, strict=True):
            if identifier != m['contract'] or result not in ('pass', 'fail'):
                raise ValueError('Mismatched route and scene data')
            missing = bool(m['missing_resources'] or not m['scene_resource_present'])
            blocked += int(missing)
            for section, mechanic in (
                    ('interaction', 'stock item use and prompt'),
                    ('interaction', 'timed action and interruption'),
                    ('inventory', 'hidden application model'),
                    ('inventory', 'physical hand-in, award retirement and recipient reset'),
                    ('actors', 'body bag retirement'),
                    ('actors', 'guest continues a streamed-out host route'),
                    ('actors', 'host continues a streamed-out guest route'),
                    ('story', 'new live action after a participant route'),
                    ('presentation', 'motion after late pose'),
                    ('presentation', 'paired skeletons through owner and screenplay changes'),
                    ('lifecycle', 'exit or restart after play')):
                writer.writerow([m.get('location'), identifier, m.get('type'), m['scene'], section, mechanic,
                                 'PARTIALLY IMPLEMENTED', 'BLOCKED' if missing else 'PARTIALLY IMPLEMENTED', result])
    print(f'{len(missions)} descriptors, {11*len(missions)} rows, {blocked} descriptors missing resources, 0 live verifications')


if __name__ == '__main__':
    report(Path(sys.argv[1]))
