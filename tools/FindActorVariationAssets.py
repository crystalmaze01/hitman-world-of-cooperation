"""List mounted variation presets and the templates which place them."""
import argparse
from pathlib import Path

import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))

from CheckTalkPrompts import find_templates
from CheckVariationSetters import NATIVE_SETTER


def scan(runtime, output):
    presets = find_templates(runtime, NATIVE_SETTER)
    owners = find_templates(runtime, {NATIVE_SETTER, *(key for key, _ in presets)})
    output.mkdir(parents=True, exist_ok=True)
    for name, entries in (("presets", presets), ("owners", owners)):
        path = output / (name + ".tsv")
        path.write_text("".join(f"{key}\t{mount}\n" for key,mount in sorted(entries)), encoding="utf-8")
        print(f"{len(entries)} mounted {name}")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("runtime", type=Path)
    cli.add_argument("output", type=Path)
    args = cli.parse_args()
    scan(args.runtime, args.output)
