"""Compile the distributed give-item patch and check the native availability graph.

Pass the directory of extracted 3.300 entity JSON/metadata and SMF's Third-Party
directory. All generated game resources are temporary and stay on this machine.
"""
import argparse
import copy
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))

from CheckStoryAssets import dependencies
from CheckStoryTerminals import fields


GIVE = "003CBBEAB1E01A3D"
TOOL = "996b9a0ecc3397ae"
STOCK = "ad037d9b5f4ad118"
GATE = "c470003600000001"
ALL = "c470003600000002"


def read(path):
    return json.loads(path.read_bytes())


def gate_graph(nodes):
    assert nodes[GATE]["properties"]["m_bValue"]["value"] is True
    assert nodes[GATE]["factory"] == nodes["acdf495297462231"]["factory"]
    assert nodes[ALL]["factory"] == nodes["49742440b6dcfa53"]["factory"]
    props = nodes[ALL]["properties"]
    assert props["m_eEvaluation"]["value"] == "ALL"
    assert props["m_aValues"]["value"] == [STOCK, GATE]
    assert nodes[TOOL]["properties"]["m_aValues"]["value"] == [ALL]


def visibility(directory, meta):
    key = "0063B543A57D048B"
    template = read(directory / (key + ".TEMP.json"))
    bp = dependencies(meta[key])[template["blueprintIndexInResourceHeader"]]
    blueprint = read(directory / (bp + ".TBLU.json"))
    nodes = blueprint["subEntities"]
    index = {x["entityId"]: i for i, x in enumerate(nodes)}
    external, visible, interact = [index[int(x, 16)] for x in
                                   ("bd9947a33a105614", "51e98ff8e653596c", "612734c54b707f46")]
    aliases = nodes[blueprint["rootEntityIndex"]]["propertyAliases"]
    assert {"entityID": external, "sAliasName": "m_aValues", "sPropertyName": "m_aValues"} in aliases
    def references(i, field):
        return [v["entityIndex"] for v in fields(template["subEntities"][i])[field]]
    assert external in references(visible, "m_aValues")
    for field in ("m_ConditionList_Usable", "m_ConditionList_Visible"):
        assert visible in references(interact, field)


def check(directory, tools, patch):
    meta = {p.name[:16]: p for p in directory.rglob("*.TEMP.meta")}
    visibility(directory, meta)
    source = directory / (GIVE + ".TEMP.json")
    bp = dependencies(meta[GIVE])[read(source)["blueprintIndexInResourceHeader"]]
    doc = read(patch)
    assert doc["tempHash"] == GIVE and doc["tbluHash"] == bp and doc["patchVersion"] == 6
    with tempfile.TemporaryDirectory() as name:
        tmp = Path(name)
        def run(program, *args):
            result = subprocess.run([tools / program, *args], cwd=tmp, capture_output=True)
            if result.returncode:
                raise RuntimeError((result.stdout + result.stderr).decode(errors="replace")[-2000:])
        def metadata(path):
            copied = tmp / path.name
            shutil.copyfile(path, copied)
            run("rpkg-cli.exe", "-hash_meta_to_json", copied)
            return str(copied) + ".JSON"
        def convert(factory, factory_meta, blueprint, blueprint_meta, output):
            run("quickentity-rs.exe", "entity", "convert", "-i", factory, "-j", factory_meta,
                "-k", blueprint, "-l", blueprint_meta, "-o", output, "--lossless")

        convert(source, metadata(meta[GIVE]), directory / (bp + ".TBLU.json"),
                metadata(next(directory.rglob(bp + ".TBLU.meta"))), "base.json")
        (tmp / "empty.json").write_text(json.dumps(dict(doc, patch=[])), encoding="utf-8")
        for p, out in (("empty.json", "stock.json"), (patch, "patched.json")):
            run("quickentity-rs.exe", "patch", "apply", "-i", "base.json", "-j", p, "-o", out)
        game = read(tmp / "patched.json")
        gate_graph(game["entities"])
        normalized = copy.deepcopy(game)
        del normalized["entities"][GATE], normalized["entities"][ALL]
        normalized["entities"][TOOL]["properties"]["m_aValues"]["value"] = [STOCK]
        if normalized != read(tmp / "stock.json"):
            raise ValueError("the patch changed another stock condition or entity")

        run("quickentity-rs.exe", "entity", "generate", "-i", "patched.json", "-o", "f.json",
            "-p", "fm.json", "-q", "b.json", "-r", "bm.json")
        for kind, prefix in (("TEMP", "f"), ("TBLU", "b")):
            run("ResourceTool.exe", "HM3", "generate", kind, prefix + ".json", prefix + ".bin")
            run("ResourceTool.exe", "HM3", "convert", kind, prefix + ".bin", prefix + "-read.json")
        convert("f-read.json", "fm.json", "b-read.json", "bm.json", "decoded.json")
        gate_graph(read(tmp / "decoded.json")["entities"])
    print("PASS stock visibility and usability both depend on the original SingleTool condition.")
    print("PASS two added nodes and one replaced reference; all other normalized stock data matched.")
    print("PASS native TEMP and TBLU generated, decoded, and verified for both conditions and ALL.")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("assets", type=Path)
    cli.add_argument("tools", type=Path)
    cli.add_argument("--patch", type=Path, default=Path(__file__).resolve().parents[1] /
                     "content/PhysicalHandIns/content/chunk0/003CBBEAB1E01A3D.entity.patch.json")
    args = cli.parse_args()
    check(args.assets.resolve(), args.tools.resolve(), args.patch.resolve())
