"""Make mutually exclusive player downloads from the release tree, with no nested archives."""
import argparse
import hashlib
import json
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

sys.path.insert(0, str(Path(__file__).resolve().parent))
from PackageWindows import build_client

PREFIX = "HITMAN-World-of-Cooperation-Build29-Rev88"
DOCS = "World-of-Cooperation/"
DLL = "Retail/mods/HitmanWoC.dll"
MODULES = ("ActorVariations", "PhysicalHandIns", "ProfessionRoutes",
           "StoryActPhases", "StoryApproaches")
PEACOCK = "Peacock/plugins/WorldOfCooperation.plugin.js"
SMF = "mod-mgr/Mods/"


def contents(client, peacock):
    files = {DLL: client.read(DLL)}
    for item in ("INSTALL.md", "NOTICE.txt", "LICENSE", "CREDITS.md", "DISCLAIMER.md"):
        files[DOCS + item] = client.read(DOCS + item)
    names = {}
    for entry in client.namelist():
        if not entry.startswith(DOCS):
            continue
        rel = entry[len(DOCS):]
        if rel.startswith(tuple(m + "/" for m in MODULES)):
            names[SMF + rel] = entry
        elif rel.startswith("NativeMenu/auto/SMF/"):
            folder = rel[len("NativeMenu/auto/SMF/"):]
            if folder.startswith("WorldOfCooperationPause/") or (
                    not peacock and folder.startswith("WorldOfCooperationMenu/")):
                names[SMF + folder] = entry
        elif peacock and rel == "NativeMenu/auto/" + PEACOCK:
            names[PEACOCK] = entry
    files.update({rel: client.read(entry) for rel, entry in names.items()})
    if (PEACOCK in files) != peacock or (SMF + "WorldOfCooperationMenu/manifest.json" in files) == peacock:
        raise ValueError("Invalid main-menu provider")
    ids = set()
    for mod in MODULES + ("WorldOfCooperationPause",) + (() if peacock else ("WorldOfCooperationMenu",)):
        folder = SMF + mod + "/"
        manifest = json.loads(files[folder + "manifest.json"])
        if manifest["id"] in ids:
            raise ValueError("Duplicate SMF module")
        ids.add(manifest["id"])
        for script in manifest.get("scripts", []):
            if folder + script not in files:
                raise ValueError("Missing staging script " + script)
        if mod == "StoryActPhases" and manifest["version"] != "1.3.1":
            raise ValueError("Wrong screenplay module")
        if not any(path.startswith(folder + "content/") for path in files):
            raise ValueError("Missing content for " + mod)
    variant = "Peacock" if peacock else "Offline"
    instructions = (
        "Copy Peacock/plugins/WorldOfCooperation.plugin.js to your Peacock plugins folder.\n"
        "Leave HUB disabled in SMF. The Peacock download does not include Hub (AUTO)."
        if peacock else
        "Enable HUB in SMF (Hub (AUTO), folder WorldOfCooperationMenu). Use the offline game menu."
    )
    files["README-FIRST.txt"] = f"""HITMAN World of Cooperation Build 29 / Revision 88   /   {variant}   /   Windows x64

Simple Mod Framework (SMF) is required on both PCs, including the Peacock setup.
Read World-of-Cooperation/INSTALL.md for the module list and troubleshooting.

1. Back up your saves and mods. Close HITMAN and Peacock. Install ZHMModSDK 4.2.1 and SMF.
2. Copy Retail/mods/HitmanWoC.dll to the matching game folder. Keep only one co-op DLL.
3. Copy the folders inside mod-mgr/Mods to your SMF Mods directory.
   Each module needs its own folder containing manifest.json.
4. {instructions}
5. Open SMF Mod Manager. Enable all six shared modules, including Pause (AUTO).
   Select Apply Enabled Mods to deploy. Wait for deployment to finish successfully.
6. Start Peacock if used. Launch HITMAN and enable HitmanWoC in ZHMModSDK.
   Restart HITMAN if prompted. Open Co-op in the main menu.

F5 opens chat. Tap F6 to mark or clear. Hold F6, choose an arrow and release F6 to send.
Hold H near a downed partner to revive them.

Push can still send a partner over a ledge. A fix is planned for a future update.
The matching GPL source is on the same release page in {PREFIX}-Source.zip.
""".encode()
    if any(n.lower().endswith((".ini", ".log", ".exe", ".zip", ".rar", ".7z", ".dmp"))
           or (n.lower().endswith(".dll") and n != DLL) for n in files):
        raise ValueError("Unexpected client file")
    files[DOCS + "SHA256SUMS.txt"] = "".join(
        hashlib.sha256(data).hexdigest() + "  " + name + "\n" for name, data in sorted(files.items())
    ).encode()
    return files


def release(build, output):
    output.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=output) as temp:
        bundle = Path(temp) / "bundle.zip"
        build_client(build, bundle)
        with ZipFile(bundle) as client:
            for variant in ("Peacock", "Offline"):
                payload = contents(client, variant == "Peacock")
                result = Path(temp) / f"{PREFIX}-{variant}.zip"
                with ZipFile(result, "w") as archive:
                    for name, data in sorted(payload.items()):
                        entry = ZipInfo(name, (1980, 1, 1, 0, 0, 0))
                        entry.create_system = 0
                        entry.external_attr = 0x20
                        archive.writestr(entry, data, compress_type=ZIP_DEFLATED, compresslevel=7)
                with ZipFile(result) as archive:
                    if archive.testzip() is not None:
                        raise ValueError("Archive verification failed")
                result.replace(output / result.name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    release(args.build, args.output)
