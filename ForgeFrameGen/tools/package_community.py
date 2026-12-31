"""Package the full community runtime using explicitly supplied release assets."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import zipfile

VERSION = "1.2.5"
SOURCE = "https://github.com/mimiichiu/ForgeFrameGen-Community"
COMMUNITY = Path("BepInEx/plugins/ForgeFrameGen-Community")
PATCHERS = Path("BepInEx/patchers/ForgeFrameGen-Community")
NATIVE = ("ForgeFrameGen.Native.dll", "ForgeFrameGen.XeFG.dll", "ForgeFrameGen.WarpInput.dll", "MFGUnlocker.dll")
OPTIONAL = ("libxell.dll", "libxess_fg.dll", "nvngx_latewarp.dll")
LICENSES = ("Intel-XeSS-Headers-LICENSE.txt", "MFG-Unlocker-LICENSE.txt", "NVIDIA-NVAPI-LICENSE.txt",
            "reflex2-warp-lab-LICENSE.txt", "Reflex2Warp-LICENSE.txt")
README = """# ForgeFrameGen Community 1.2.5

Unofficial community runtime replacement for NAinfini ForgeFrameGen 1.2.0, with XeFG, multipliers, latency telemetry, and experimental in-game Reflex 2 Frame Warp. The expansion depends on the official ForgeFrameGen and ForgeCore packages.

## Installation

Install the dependencies declared in manifest.json. Close GTFO before installing. Remove any earlier Community extension package (including duplicates) before installing this release. Keep the official NAinfini packages installed.

## Runtime architecture

The package contains the complete compiled ForgeFrameGen.Community.Runtime.dll and ForgeFrameGen.Native.dll. The managed assembly is shipped in patchers alongside the Community preloader so BepInEx does not discover it as a second independent plugin. The preloader checks the installed official 1.2.0 version, copies the complete DLLs and required dependency SDK libraries into a cache folder, and selects the community implementation for the original plugin registration using Harmony. The original files remain intact. No binary delta files or binary reconstruction are used.

The native code is a compiled C++ DirectX bridge. The package also contains the native XeFG and WarpInput DLLs. The latter captures raw mouse movement while Frame Warp is active. MFGUnlocker is a modified headless build; the preparation script is public. Vendor runtime DLLs retain their own license terms. Source and build instructions: https://github.com/mimiichiu/ForgeFrameGen-Community

Independent high-refresh-rate presentation is excluded from compilation. Experimental in-game Frame Warp remains available and is mutually exclusive with frame generation. AI-assisted development was used. GPU compatibility and timing support vary. The full runtime approach removes binary delta files; native code and runtime redirection still require independent reviewer examination.

## Credits

Thanks to NAinfini, dashdogy, Xander Frangos, chasmlol, JeanueOW and the NVIDIA, AMD and Intel teams. See the bundled notices and licenses.
"""

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--preloader", type=Path, required=True)
    parser.add_argument("--assets", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    out = args.output
    out.mkdir(parents=True, exist_ok=False)
    community = out / COMMUNITY
    patchers = out / PATCHERS
    community.mkdir(parents=True)
    patchers.mkdir(parents=True)
    assets = args.assets / COMMUNITY
    shutil.copy2(args.build / "ForgeFrameGen.Community.Runtime.dll", patchers)
    shutil.copy2(args.preloader, patchers / "ForgeFrameGen.Community.Preloader.dll")
    for name in NATIVE:
        shutil.copy2(args.build / name, community)
    for name in OPTIONAL:
        source = assets / name
        if source.is_file():
            shutil.copy2(source, community)
    for name in LICENSES + ("CREDITS.md",):
        shutil.copy2(assets / name, community)
    shutil.copytree(args.build / "lang", community / "lang")
    for name in ("icon.png", "ForgeFrameGen-LICENSE.txt"):
        shutil.copy2(args.assets / name, out)
    manifest = dict(name="ForgeFrameGen_Community", version_number=VERSION, website_url=SOURCE,
        description="Community full DLL runtime for ForgeFrameGen 1.2.0: XeFG, extended telemetry, experimental Reflex 2 Frame Warp and history repair.",
        dependencies=["BepInEx-BepInExPack_GTFO-3.2.4", "NAinfini-ForgeCore-1.2.0", "NAinfini-ForgeFrameGen-1.2.0"])
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    (out / "README.md").write_text(README, encoding="utf-8")
    (out / "CHANGELOG.md").write_text("# 1.2.5\n\n- Ship complete compiled DLLs; remove binary delta reconstruction.\n- Discover dependency directories recursively for mod managers.\n- Remove independent high-refresh presentation from the compiled native runtime.\n- Preserve existing in-game Frame Warp, XeFG, DLSS and FSR functionality.\n", encoding="utf-8")
    hashes = []
    for file in sorted(out.rglob("*.dll")):
        hashes.append(f"{hashlib.sha256(file.read_bytes()).hexdigest()}  {file.relative_to(out).as_posix()}")
    (out / "SHA256SUMS.txt").write_text("\n".join(hashes) + "\n", encoding="utf-8")
    archive = out.with_suffix(".zip") if not out.name.endswith(VERSION) else Path(str(out) + ".zip")
    with zipfile.ZipFile(archive, "x", zipfile.ZIP_DEFLATED) as package:
        for file in sorted(out.rglob("*")):
            if file.is_file():
                package.write(file, file.relative_to(out).as_posix())
    with zipfile.ZipFile(archive) as package:
        assert package.testzip() is None
        assert all("delta" not in name.lower() for name in package.namelist())
    print(archive)

if __name__ == "__main__":
    main()
