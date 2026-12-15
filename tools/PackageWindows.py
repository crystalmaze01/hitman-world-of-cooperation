"""Package the Windows client from an existing Release build using an explicit file list."""
import argparse
import csv
import re
import hashlib
from pathlib import Path
from tempfile import NamedTemporaryFile
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo


def build_client(build, output):
    source = Path(__file__).resolve().parents[1]
    docs = "World-of-Cooperation/"
    files = {
        "Retail/mods/HitmanWoC.dll": build / "plugin/HitmanWoC.dll",
        docs + "tools/HitmanCoop-NetTest.exe": build / "core/HitmanCoop-NetTest.exe",
    }
    for name in ("INSTALL.md", "NOTICE.txt", "hitmancoop.example.ini", "LICENSE",
                 "CREDITS.md", "DISCLAIMER.md"):
        files[docs + name] = source / name
    companion = "PhysicalHandIns/"
    for name in ("manifest.json", "content/chunk0/003CBBEAB1E01A3D.entity.patch.json"):
        files[docs + companion + name] = source / "content" / companion / name
    companion = "ProfessionRoutes/"
    for name in (
        "manifest.json",
        "content/chunk0/006C015FCF2E9306.entity.patch.json",
        "content/chunk1/00A55B7C2269E21C.entity.patch.json",
        "content/chunk10/00485E0056F1C836.entity.patch.json",
        "content/chunk19/0039D08759AEA3B1.entity.patch.json",
        "content/chunk22/0020D3DA0B3E61CB.entity.patch.json",
        "content/chunk22/00FF669B19E4711A.entity.patch.json",
        "content/chunk23/00A05A8C665D92FC.entity.patch.json",
        "content/chunk24/0068EE3250015E47.entity.patch.json",
        "content/chunk25/006288809929B000.entity.patch.json",
        "content/chunk25/0092DA4509A54927.entity.patch.json",
        "content/chunk26/0049E69D598D20AD.entity.patch.json",
        "content/chunk26/006026A87FB981F5.entity.patch.json",
        "content/chunk26/00E1662098FA6845.entity.patch.json",
        "content/chunk26/00E1C1FC63CCA361.entity.patch.json",
        "content/chunk27/003A5474312D63CD.entity.patch.json",
    ):
        files[docs + companion + name] = source / "content" / companion / name
    companion = "StoryApproaches/"
    for name in ("manifest.json", "content/chunk26/00506E5E344E8BEB.entity.patch.json",
                 "content/chunk27/006D465C6F70C066.entity.patch.json"):
        files[docs + companion + name] = source / "content" / companion / name
    companion = "StoryActPhases/"
    files[docs + companion + "StageSharedTemplate.ts"] = source / "content" / companion / "StageSharedTemplate.ts"
    for name in (
        "manifest.json",
        "content/chunk0/0080B3E313E4A3F4.entity.patch.json",
        "content/chunk0/00D8E7C291673A12.entity.patch.json",
        "content/chunk22/009AAFAC5EA2ABC8.entity.patch.json",
        "content/chunk24/0000C3CE492807D2.entity.patch.json",
        "content/chunk24/00548596858A571E.entity.patch.json",
        "content/chunk25/004868F794D35933.entity.patch.json",
        "content/chunk26/003F0148E4E084EC.entity.patch.json",
        "content/chunk26/00506E5E344E8BEB.entity.patch.json",
        "content/chunk26/006026A87FB981F5.entity.patch.json",
        "content/chunk27/006D465C6F70C066.entity.patch.json",
        "content/chunk27/00B69DB24675E6EC.entity.patch.json",
        "content/chunk28/00E82C0CA44519E1.entity.patch.json",
        "content/chunk8/004D01552885A9C2.entity.patch.json",
        "content/chunk8/0070259947D3EC5F.entity.patch.json",
        "content/chunk8/00E82C0CA44519E1.entity.patch.json",
    ):
        files[docs + companion + name] = source / "content" / companion / name
    companion = "ActorVariations/"
    manifest = source / "content" / companion / "manifest.json"
    files[docs + companion + "manifest.json"] = manifest
    files[docs + companion + "RestoreNumericProperties.ts"] = manifest.parent / "RestoreNumericProperties.ts"
    catalog = source / "validation/controlled-actor-variations.tsv"
    with catalog.open(encoding="utf-8", newline="") as stream:
        for row in csv.DictReader(stream, delimiter="\t"):
            key = row["mission_template"]
            archive = re.fullmatch(r"(chunk\d+)(?:patch\d+)?\.rpkg", row["archive"])
            if not archive or not re.fullmatch(r"[0-9A-F]{16}", key):
                raise ValueError(f"Invalid actor variation placement for {key}")
            name = f"content/{archive[1]}/{key}.entity.patch.json"
            files[docs + companion + name] = manifest.parent / name
    for lang in ("auto", "en", "ru"):
        for rel in ("SMF/WorldOfCooperationPause/manifest.json",
                    "SMF/WorldOfCooperationPause/blobs/images/woc/mission.png",
                    "SMF/WorldOfCooperationPause/blobs/images/woc/controls.png",
                    "SMF/WorldOfCooperationPause/content/chunk0/003EAC72BD9402A6.JSON.patch.json",
                    "Peacock/plugins/WorldOfCooperation.plugin.js", "SMF/WorldOfCooperationMenu/manifest.json",
                    "SMF/WorldOfCooperationMenu/content/chunk0/006431586DD52311.JSON.patch.json"):
            name = "NativeMenu/" + lang + "/" + rel
            files[docs + name] = source / name
    # Read the full allowlist before replacing any previous archive.
    contents = {name: path.read_bytes() for name, path in sorted(files.items())}
    hashes = [hashlib.sha256(data).hexdigest() + "  " + name for name, data in contents.items()]
    contents[docs + "SHA256SUMS.txt"] = ("\n".join(hashes) + "\n").encode()
    output.parent.mkdir(parents=True, exist_ok=True)
    with NamedTemporaryFile(dir=output.parent, delete=False) as handle:
        temporary = Path(handle.name)
    try:
        with ZipFile(temporary, "w") as archive:
            for name, data in contents.items():
                entry = ZipInfo(name, (1980, 1, 1, 0, 0, 0))
                entry.create_system = 0
                entry.external_attr = 0x20
                archive.writestr(entry, data, compress_type=ZIP_DEFLATED, compresslevel=7)
        temporary.replace(output)
    finally:
        temporary.unlink(missing_ok=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    build_client(args.build, args.output)
