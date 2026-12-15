"""Package the HCR1 relay using the matching official Windows embeddable Python."""
from pathlib import Path
import argparse
import os
import shutil
import subprocess
import tempfile
import zipfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runtime", type=Path)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    runtime = args.runtime.resolve()
    out = args.destination.resolve()
    out.mkdir(parents=True, exist_ok=True)
    (out/"runtime").mkdir(exist_ok=True)
    if os.name!="nt" or not (runtime/"python.exe").is_file() or not (runtime/"LICENSE.txt").is_file():
        raise SystemExit("Supply an extracted Windows embeddable Python distribution.")
    for path in runtime.iterdir():
        if path.is_file():
            shutil.copyfile(path, out/"runtime"/path.name)
    source = Path(__file__).with_name("relay.py").resolve()
    # Compile with the exact interpreter that will run the archive.
    with tempfile.TemporaryDirectory() as temp:
        cache = Path(temp)/"__main__.pyc"
        subprocess.run([str(runtime/"python.exe"),"-I","-B","-c",
            "import py_compile,sys; py_compile.compile(sys.argv[1],sys.argv[2],dfile='relay.py',"
            "doraise=True,invalidation_mode=py_compile.PycInvalidationMode.UNCHECKED_HASH)",str(source),str(cache)],
            check=True)
        with zipfile.ZipFile(out/"Relay.pyz","w",zipfile.ZIP_DEFLATED) as archive:
            archive.write(cache,"__main__.pyc")
    (out/"Start Relay.cmd").write_bytes(
        b'@echo off\r\n"%~dp0runtime\\python.exe" -I -B "%~dp0Relay.pyz" %*\r\nexit /b %errorlevel%\r\n')


if __name__=="__main__":
    main()
