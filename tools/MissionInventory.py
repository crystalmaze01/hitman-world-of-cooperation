"""Cross-check an exported contract index against local RPKG resource tables.
Input JSON rows: id, title, scene, location, type, bricks (array), group (array).
Reads only archive headers and public resource names. No player or career data.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct


def resource(name):
    suffix = "pc_entitytemplate" if name.lower().endswith(".entity") else "pc_entitytype"
    reference = "[" + name.lower() + "]." + suffix
    return int(hashlib.md5(reference.encode("utf-8")).hexdigest()[2:16], 16)


def archives(runtime):
    files = []
    for path in runtime.glob("chunk*.rpkg"):
        match = re.fullmatch(r"chunk(\d+)(?:patch(\d+))?", path.stem.lower())
        if match:
            files.append((int(match[1]), int(match[2] or 0), path))
    return sorted(files)


def read_table(stream, path, patch):
    magic = stream.read(4)
    if magic not in (b"2KPR", b"GKPR"):
        raise ValueError(f"Unknown archive format in {path.name}")
    stream.seek(13 if magic == b"2KPR" else 4)
    count, table, info_size = struct.unpack("<III", stream.read(12))
    if table != count * 20:
        raise ValueError(f"Invalid table size in {path.name}")
    removed = b""
    if patch:
        number, = struct.unpack("<I", stream.read(4))
        removed = stream.read(8 * number)
        if len(removed) != 8 * number:
            raise ValueError(f"Short tombstone table in {path.name}")
    entries = stream.read(table)
    if len(entries) != table:
        raise ValueError(f"Short table in {path.name}")
    return removed, entries, info_size


def installed(runtime, wanted):
    families = {}
    files = archives(runtime)
    for chunk, patch, path in files:
        live = families.setdefault(chunk, set())
        with path.open("rb") as stream:
            removed, entries, _ = read_table(stream, path, patch)
            live.difference_update(x for x, in struct.iter_unpack("<Q", removed))
            live.update(x for x, in struct.iter_unpack("<Q12x", entries) if x in wanted)
    return set().union(*families.values()), len(files)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("index", type=Path)
    parser.add_argument("runtime", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--hash-list", type=Path, help="Local RPKG hash_list.txt for unlisted scene roots")
    args = parser.parse_args()
    contracts = json.loads(args.index.read_text("utf-8"))
    rows = []
    wanted = set()
    for c in contracts:
        names = [c["scene"], *(c.get("bricks") or [])]
        ids = {n: resource(n) for n in names if n}
        wanted.update(ids.values())
        rows.append((c, ids))
    scene_roots = {}
    if args.hash_list:
        pattern = re.compile(r"^([0-9A-F]{16})\.TEMP,\[(assembly:/[^\]]*/scenes/missions/[^\]]+\.entity)\]\.pc_entitytemplate$", re.I)
        with args.hash_list.open(encoding="utf-8-sig",errors="replace") as source:
            for line in source:
                match = pattern.match(line.strip())
                if match and re.match(r"^_?scene(?:_|\.)",match[2].rsplit("/",1)[-1],re.I):
                    scene_roots[match[2].lower()] = int(match[1],16)
    live, count = installed(args.runtime, wanted.union(scene_roots.values()))
    matrix = []
    lines = []
    for c, ids in rows:
        missing = [n for n, key in ids.items() if key not in live]
        matrix.append(dict(contract=c["id"], title=c.get("title"), location=c.get("location"),
                           type=c.get("type"), group=bool(c.get("group")), scene=c["scene"],
                           bricks=c.get("bricks") or [], missing_resources=missing,
                           scene_resource_present=bool(c["scene"]) and resource(c["scene"]) in live,
                           live_game="untested"))
        if c["scene"]:
            lines.append("\t".join((c["id"], c["scene"], "|".join(c.get("bricks") or []))))
    catalog_scenes={row["scene"].lower() for row in matrix}
    unlisted=[]
    for name,key in sorted(scene_roots.items()):
        if key in live and name not in catalog_scenes:
            label=f"resource-{key:016X}"
            unlisted.append(dict(id=label, scene=name, live_game="untested"))
            lines.append(label+"\t"+name+"\t")
    args.output.mkdir(parents=True, exist_ok=True)
    (args.output/"missions.json").write_text(json.dumps({"archives":count,"missions":matrix,"unlisted_scene_roots":unlisted},
        ensure_ascii=False,indent=2),encoding="utf-8")
    (args.output/"scenes.tsv").write_text("\n".join(lines)+"\n",encoding="utf-8")
    print(f"{count} archives, {len(rows)} catalog entries, {len(lines)} scene descriptors, "
          f"{len(live & wanted)}/{len(wanted)} referenced resources present; {len(unlisted)} additional installed scene roots")


if __name__ == "__main__":
    main()
