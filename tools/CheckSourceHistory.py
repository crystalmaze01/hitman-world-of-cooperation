"""Locate unchanged runs in previously edited files without copying source into the report.

Run python tools/CheckSourceHistory.py <local upstream checkout> from the project root.
The output is Markdown. Only exact, consecutive matches after filtering are considered.
"""
import argparse
from collections import Counter
import io
from pathlib import Path
import subprocess
import zipfile
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from AuditUpstream import BASE, ROOT

WIDTH = 12
FOLDERS = ('core/include', 'core/src', 'plugin/Src')
SUFFIXES = ('.c', '.cpp', '.h', '.hpp', '.inl')


def windows(data):
    lines = []
    for pos, raw in enumerate(data.splitlines(), start=1):
        row = raw.strip()
        if row.startswith((b'//', b'/*', b'*', b'#')) or not row.strip(b'{}; \t'):
            continue
        lines.append((pos, row))
    for i in range(len(lines) - WIDTH + 1):
        part = lines[i:i+WIDTH]
        yield tuple(line for _, line in part), (part[0][0], part[-1][0])


def report(checkout):
    source = subprocess.check_output(['git', '-C', str(checkout), 'archive',
                                      '--format=zip', BASE, *FOLDERS])
    before = {}
    with zipfile.ZipFile(io.BytesIO(source)) as archive:
        for path in sorted(archive.namelist()):
            if path.endswith(SUFFIXES) and '/tests/' not in path:
                before[path] = archive.read(path).replace(b'\r\n', b'\n')
    after = {p.relative_to(ROOT).as_posix():p.read_bytes().replace(b'\r\n', b'\n')
             for folder in FOLDERS for p in sorted((ROOT / folder).rglob('*'))
             if p.suffix in SUFFIXES and 'tests' not in p.parts}
    # Search new paths too, so splitting a module does not obscure a move.
    locations = {}
    for path, data in after.items():
        for key, span in windows(data):
            locations.setdefault(key, {}).setdefault(path, span)
    rows = []
    for path, data in before.items():
        if after.get(path) == data:
            rows.append((path, 'Identical', 'Whole file', path))
            continue
        selected = None
        for key, (first, last) in windows(data):
            if key not in locations:
                continue
            hits = locations[key]
            destination = path if path in hits else next(iter(hits))
            start, end = hits[destination]
            candidate = (path, 'Matching run', f'{first}–{last}', f'{destination} L{start}–{end}')
            if selected is None or destination == path:
                selected = candidate
            if destination == path:
                break
        rows.append(selected or (path, 'No run found', '—', '—'))
    counts = Counter(row[1] for row in rows)
    print('# Source history for World of Cooperation P29 Fix 74\n')
    print(f'The reference is HITMAN Co-op 0.15.0 by Jordan Rodrigues at Git revision {BASE}. '
          'Crystal Maze maintains World of Cooperation. The current source still includes upstream code.\n')
    print(f'Of {len(rows)} original core and plugin paths, {counts["Identical"]} match in full after CRLF normalization. '
          f'{counts["Matching run"]} more have a matching run in the current tree. '
          f'For {counts["No run found"]} paths this check found no such run.\n')
    print(f'A run consists of {WIDTH} consecutive equal lines after trimming outer whitespace and skipping '
          'blank lines, brace-only lines, lines starting with //, /*, *, # and lines containing only semicolons or braces. '
          'This mechanical filter is not a language parser. Ranges include intervening skipped lines. '
          'The scan includes new destination files under core/include, core/src and plugin/Src. '
          'It excludes tests, the relay, tools, resources and build files. A match can include boilerplate. '
          'Missing matches do not establish independent authorship. These counts do not measure ownership.\n')
    print('| Original path | Comparison | Original lines | Example in this release |')
    print('| --- | --- | --- | --- |')
    for row in rows:
        print('| ' + ' | '.join(row) + ' |')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkout', type=Path)
    report(parser.parse_args().checkout)
