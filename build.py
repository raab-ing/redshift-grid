from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parent
BUILD = ROOT / "build"
ARTIFACTS = ROOT / "artifacts"


def require(name):
    path = shutil.which(name)
    if not path:
        raise SystemExit(f"Required tool not found on PATH: {name}")
    return path


def run(command):
    print("+", " ".join(str(part) for part in command))
    subprocess.run([str(part) for part in command], cwd=ROOT, check=True)


def main():
    BUILD.mkdir(exist_ok=True)
    ARTIFACTS.mkdir(exist_ok=True)

    windres = require("windres")
    cxx = require("g++")
    wix = require("wix")

    resource_obj = BUILD / "resources.o"
    screensaver = ARTIFACTS / "RedshiftGrid.scr"
    installer = ARTIFACTS / "RedshiftGridSetup.msi"

    run([windres, "resources/app.rc", "-O", "coff", "-o", resource_obj])
    run([
        cxx,
        "-std=c++17",
        "-O2",
        "-Wall",
        "-Wextra",
        "-municode",
        "-mwindows",
        "-static",
        "-static-libgcc",
        "-static-libstdc++",
        "src/main.cpp",
        resource_obj,
        "-o",
        screensaver,
        "-ld3d11",
        "-ldxgi",
        "-ld3dcompiler",
        "-lwindowscodecs",
        "-lshlwapi",
        "-lole32",
        "-lshell32",
        "-luser32",
        "-lgdi32",
        "-lkernel32",
    ])
    run([wix, "build", "-arch", "x64", "-pdbtype", "none", "-b", ROOT, "installer/Package.wxs", "-o", installer])
    run([wix, "msi", "validate", installer])

    for artifact in (screensaver, installer):
        print(f"{artifact.name}: {artifact.stat().st_size:,} bytes")


if __name__ == "__main__":
    sys.exit(main())
