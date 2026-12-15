"""Reproducible corresponding source for the public release. Read committed files only."""
from pathlib import Path
import argparse
import hashlib
import subprocess
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from PackageNexus import PREFIX

ROOT = Path(__file__).resolve().parents[1]
FOLDERS = {"core", "plugin", "tools", "NativeMenu", "content", "server", "validation", "docs", ".github"}
FILES = {".gitignore", ".gitattributes", "BUILD.txt", "CMakeLists.txt", "CREDITS.md", "DISCLAIMER.md",
         "hitmancoop.example.ini", "INSTALL.md", "LICENSE", "NOTICE.txt", "README.md", "RELEASE.md", "SOURCE_HISTORY.md"}


def git(*args):
    return subprocess.check_output(["git", "-C", str(ROOT), *args])


def release(output):
    if git("status", "--porcelain", "--untracked-files=no"):
        raise RuntimeError("Commit or set aside tracked changes before packaging")
    paths = git("ls-tree", "-r", "--name-only", "-z", "HEAD").decode("utf-8").split("\0")
    selected = sorted(p for p in paths if p in FILES or p.partition("/")[0] in FOLDERS)
    if not FILES.issubset(selected):
        raise RuntimeError("Missing public source files")
    output.mkdir(parents=True, exist_ok=True)
    package = output / (PREFIX + "-Source.zip")
    # Use a tree archive, then normalize dates, extras and comments.
    import io
    with ZipFile(io.BytesIO(git("archive", "--format=zip", "HEAD", "--", *sorted(FILES | FOLDERS)))) as src:
        with ZipFile(package, "w") as archive:
            for name in selected:
                entry = ZipInfo(name)
                entry.create_system = 0
                entry.external_attr = 0x20
                archive.writestr(entry, src.read(name), compress_type=ZIP_DEFLATED, compresslevel=7)
    assets = [output / (PREFIX + "-" + variant + ".zip") for variant in ("Offline", "Peacock", "Source")]
    if all(f.is_file() for f in assets):
        manifest = "".join(hashlib.sha256(f.read_bytes()).hexdigest() + "  " + f.name + "\n" for f in assets)
        (output / "SHA256SUMS.txt").write_bytes(manifest.encode("ascii"))
    print(package.name, len(selected), "source files")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    release(parser.parse_args().output)
