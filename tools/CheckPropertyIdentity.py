"""Check stock and rebuilt HM3 ResourceTool TEMP JSON pairs for numeric name drift."""
import collections
import json
from pathlib import Path
import sys
import zlib


def ids(t):
    nums=collections.Counter()
    def scan(arr):
        for obj in arr:
            k=obj['nPropertyID']
            if type(k)==int:nums[(k,obj['value']['$type'])]+=1
    for node in t['subEntities']:
        scan(node.get('propertyValues',[]));scan(node.get('postInitPropertyValues',[]))
        for obj in node.get('platformSpecificPropertyValues',[]):scan([obj['propertyValue']])
    for over in t.get('propertyOverrides',[]):scan([over['propertyValue']])
    return nums


def changed(stock, deployed):
    before, after = ids(stock), ids(deployed)
    for (number, kind), missing in (before - after).items():
        alias = zlib.crc32(str(number).encode("ascii"))
        gained = after[alias, kind] - before[alias, kind]
        if gained > 0:
            yield number, alias, kind, min(missing, gained)


if __name__ == "__main__":
    paths = [Path(p) for p in sys.argv[1:]]
    if not paths or len(paths) % 2:
        raise SystemExit("Pass stock.TEMP.json rebuilt.TEMP.json pairs")
    errors = 0
    for a, b in zip(paths[::2], paths[1::2]):
        for key, alias, kind, count in changed(json.loads(a.read_bytes()), json.loads(b.read_bytes())):
            print(b.name, key, "became", alias, kind, count)
            errors += count
    print(len(paths)//2, "pairs,", errors, "altered numeric keys")
    raise SystemExit(int(errors != 0))
