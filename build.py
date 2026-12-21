from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parent
BUILD = ROOT / "build"
ARTIFACTS = ROOT / "artifacts"

# single source of truth for the product version; stamped into the MSI and
# the executable's version resource at build time
VERSION = "1.1.1"


def stamp_versions():
    """Rewrite the version fields in resources/app.rc and installer/Package.wxs
    so the MSI upgrade logic and file properties always agree with VERSION."""
    rc_path = ROOT / "resources" / "app.rc"
    rc = rc_path.read_text(encoding="utf-8")
    dotted = VERSION
    comma = VERSION.replace(".", ",") + ",0"
    import re
    rc = re.sub(r"FILEVERSION [\d,]+", f"FILEVERSION {comma}", rc)
    rc = re.sub(r'VALUE "FileVersion", "[\d.]+', f'VALUE "FileVersion", "{dotted}.0', rc)
    rc = re.sub(r'VALUE "ProductVersion", "[\d.]+', f'VALUE "ProductVersion", "{dotted}.0', rc)
    rc_path.write_text(rc, encoding="utf-8")

    wxs_path = ROOT / "installer" / "Package.wxs"
    wxs = wxs_path.read_text(encoding="utf-8")
    wxs = re.sub(r'Version="[\d.]+"', f'Version="{dotted}"', wxs)
    wxs_path.write_text(wxs, encoding="utf-8")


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

    stamp_versions()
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
