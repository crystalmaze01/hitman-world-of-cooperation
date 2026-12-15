"""Verify the deployed RPKG table for every packaged companion, including repeated TEMP IDs."""
import argparse
from collections import defaultdict
import json
from pathlib import Path
import re
import struct
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from MissionInventory import read_table


def required(content):
    mounts = defaultdict(set)
    patches = 0
    templates = defaultdict(set)
    for path in sorted(content.glob("*/content/chunk*/*.entity.patch.json")):
        data = json.loads(path.read_bytes())
        chunk = path.parent.name
        temp, tblu = data["tempHash"], data["tbluHash"]
        if not re.fullmatch("chunk[0-9]+", chunk) or any(
                not re.fullmatch("[0-9A-F]{16}", x) for x in (temp, tblu)) or path.name[:16] != temp:
            raise ValueError(f"unrecognized companion file {path.name}")
        mounts[chunk].update((temp, tblu))
        templates[path.parents[2].name, temp].add(chunk)
        patches += 1
    if not mounts:
        raise ValueError("no companion patches")
    return patches, mounts, {k: v for k, v in templates.items() if len(v) > 1}


def check(content, output):
    count, mounts, repeated = required(content)
    for (mod, key), destinations in sorted(repeated.items()):
        print(f"{mod} {key} must be patched independently in {', '.join(sorted(destinations))}")
    errors = []
    for chunk, required_ids in sorted(mounts.items()):
        archive = output / f"{chunk}patch300.rpkg"
        if not archive.is_file():
            errors.append(f"{archive.name} missing")
            continue
        with archive.open("rb") as stream:
            _, slots, _ = read_table(stream, archive, 300)
        ids = {f"{value:016X}" for value, in struct.iter_unpack("<Q12x", slots)}
        if not ids.issuperset(required_ids):
            errors.append(f"{archive.name} missing {sorted(required_ids - ids)}")
    if errors:
        raise ValueError("\n".join(errors))
    print(f"PASS {count} patches, {len(mounts)} chunk archives, {sum(map(len, mounts.values()))} required mounted resource IDs")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("content", type=Path)
    cli.add_argument("output", type=Path)
    check(**vars(cli.parse_args()))
