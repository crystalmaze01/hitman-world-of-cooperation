"""Validate both alternative installs in disposable folders, no game changes."""
import argparse
import hashlib
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from PackageNexus import PREFIX, DOCS, DLL, MODULES, PEACOCK, SMF


def verify(folder, build):
    for variant in ("Peacock", "Offline"):
        archive = folder / f"{PREFIX}-{variant}.zip"
        with ZipFile(archive) as payload:
            names = payload.namelist()
            assert len(names) == len(set(n.lower() for n in names))
            assert all(not n.startswith("/") and "\\" not in n and ":" not in n
                       and ".." not in n.split("/") for n in names)
            assert all(not n.lower().endswith((".ini", ".log", ".zip", ".pdb", ".dmp", ".exe")) for n in names)
            assert [n for n in names if n.lower().endswith(".dll")] == [DLL]
            assert payload.read(DLL) == (build / "plugin/HitmanWoC.dll").read_bytes()
            assert (PEACOCK in names) == (variant == "Peacock")
            assert (SMF + "WorldOfCooperationMenu/manifest.json" in names) == (variant == "Offline")
            for folder_name in MODULES + ("WorldOfCooperationPause",):
                assert SMF + folder_name + "/manifest.json" in names
            brief = payload.read("README-FIRST.txt").decode()
            guide = payload.read(DOCS + "INSTALL.md").decode()
            for doc in (brief, guide):
                assert "Simple Mod Framework (SMF) is required on both PCs" in doc
                assert "Apply Enabled Mods" in doc and "Pause (AUTO)" in doc
            assert ("Leave HUB disabled" in brief) == (variant == "Peacock")
            assert ("Enable HUB" in brief) == (variant == "Offline")
            for folder_name in MODULES + ("WorldOfCooperationPause", "WorldOfCooperationMenu"):
                assert ("`" + folder_name + "`") in guide
            manifest = DOCS + "SHA256SUMS.txt"
            checks = dict(line.split("  ", 1)[::-1] for line in payload.read(manifest).decode().splitlines())
            assert set(checks) == set(names) - {manifest}
            with TemporaryDirectory() as temp:
                root = Path(temp)
                for migrate in (False, True):
                    if migrate:
                        # Another mod may already have local settings in this folder.
                        for conf in ("Retail/mods.ini", "Retail/mods/HitmanWoC.ini", "Retail/mods/HitmanCoop.ini"):
                            (root / conf).write_bytes(b"fixture")
                    payload.extractall(root)
                    for name, digest in checks.items():
                        assert hashlib.sha256((root / name).read_bytes()).hexdigest() == digest
                    assert not (root / "Retail/mods/HitmanCoop.dll").exists()
                    if migrate:
                        assert [f.read_bytes() for f in (root / "Retail").rglob("*.ini")] == [b"fixture"] * 3
            print(f"PASS {variant} files={len(names)} hashes, fresh extraction and preservation of local settings")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("build", type=Path)
    opts = parser.parse_args()
    verify(opts.folder, opts.build)
