"""Compare the original core, plugin and relay source paths against a local Git object.

No network operations. Normalizes CRLF only. A changed file may still contain
upstream code. These results are not a percentage of ownership or authorship.
"""
import argparse
import io
from pathlib import Path
import subprocess
import zipfile

BASE = 'dff79c0cadcce8630c527d85953c3ad7db99cc59'
ROOT = Path(__file__).resolve().parents[1]


def audit(checkout):
    archive = subprocess.check_output(['git', '-C', str(checkout), 'archive', '--format=zip',
                                       BASE, 'core/src', 'core/include', 'plugin/Src', 'server'])
    print('HITMAN Co-op 0.15.0', BASE)
    print('Source paths in the upstream tree only. CRLF normalized. Changed files can contain upstream code.')
    with zipfile.ZipFile(io.BytesIO(archive)) as original:
        for folder in ('core/src/', 'core/include/', 'plugin/Src/', 'server/'):
            files = [n for n in original.namelist() if n.startswith(folder)
                     and n.endswith(('.py', '.cpp', '.h', '.inl', '.hpp', '.c', '.js')) and '/tests/' not in n]
            totals = dict(identical=0, changed=0, absent=0)
            for name in sorted(files):
                current = ROOT / name
                state = 'absent'
                if current.is_file():
                    a = original.read(name).replace(b'\r\n', b'\n')
                    b = current.read_bytes().replace(b'\r\n', b'\n')
                    state = 'identical' if a == b else 'changed'
                print(state, name, sep='\t')
                totals[state] += 1
            print(folder, len(files), *(f'{k}={v}' for k, v in totals.items()))


if __name__ == '__main__':
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument('checkout', type=Path)
    audit(args.parse_args().checkout)
