"""Package the full community runtime using explicitly supplied release assets."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import zipfile

VERSION = "1.2.7"
PACKAGE_NAME = "ForgeFrameGen_Extended"
SOURCE = "https://github.com/mimiichiu/ForgeFrameGen-Community"
COMMUNITY = Path("BepInEx/plugins/ForgeFrameGen-Community")
PATCHERS = Path("BepInEx/patchers/ForgeFrameGen-Community")
NATIVE = ("ForgeFrameGen.Native.dll", "MFGUnlocker.dll")
OPTIONAL = ("libxell.dll", "libxess_fg.dll", "nvngx_latewarp.dll")
LICENSES = ("Intel-XeSS-Headers-LICENSE.txt", "MFG-Unlocker-LICENSE.txt", "NVIDIA-NVAPI-LICENSE.txt",
            "reflex2-warp-lab-LICENSE.txt", "Reflex2Warp-LICENSE.txt")
README = """# ForgeFrameGen Extended

Advanced graphics extension for GTFO, based on NAinfini ForgeFrameGen 1.2.0. Extended adds XeFG multi-frame generation, expanded frame-generation controls, real-time telemetry and experimental NVIDIA Reflex 2 Frame Warp.

## Installation

Install the ForgeFrameGen and ForgeCore dependencies listed in manifest.json through your mod manager. Close GTFO before installing. Remove any earlier Community or Extended runtime replacement (including duplicate folders) to prevent two preloaders running. Keep the official NAinfini packages installed.

## Runtime architecture

The package contains seven complete DLLs. The original ForgeFrameGen 1.2.0 and ForgeCore are installed separately. The preloader checks the upstream version, copies the full community runtime and dependency SDK libraries into the runtime cache, and selects the Extended implementation using Harmony. Original files remain intact; binary delta reconstruction is not used.

The C++ DirectX bridge includes the XeFG backend and raw mouse input listener as directly compiled source modules. These were separate DLLs in prior versions and are now linked into ForgeFrameGen.Native.dll. No executable code is embedded, compressed, or extracted to hide additional DLLs.

### Managed (.NET) DLLs

- ForgeFrameGen.Community.Preloader.dll — early initialization and runtime selection.
- ForgeFrameGen.Community.Runtime.dll — Unity/BepInEx integration, menu, settings, telemetry, and camera/HUD integration.

### Native DLLs

- ForgeFrameGen.Native.dll — compiled community C++ DirectX bridge, DLSS/FSR/XeFG, XeLL/Reflex controls, timing, Frame Warp and raw mouse input.
- MFGUnlocker.dll — headless modified upstream MFG Unlocker provider. The public source and preparation script are documented in the source repository.
- libxess_fg.dll — Intel XeSS frame generation runtime.
- libxell.dll — Intel XeLL low-latency runtime.
- nvngx_latewarp.dll — NVIDIA Frame Warp runtime.

Vendor runtime DLLs retain their respective terms. The original DLSS, FSR and Streamline SDK libraries come from the official dependency. Hardware compatibility varies; the experimental in-game Frame Warp option is mutually exclusive with frame generation. Independent high-refresh-rate presentation remains excluded from the build.

## Source and release history

https://github.com/mimiichiu/ForgeFrameGen-Community

The source repository contains the native C++ sources, the managed code and build scripts. Extended continues the previous Community implementation; see the changelog for the removal of binary deltas and the DLL consolidation. AI-assisted development was used.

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
    manifest = dict(name=PACKAGE_NAME, version_number=VERSION, website_url=SOURCE,
        description="Advanced graphics extension for GTFO: XeFG, extended telemetry, DLSS and FSR controls, and experimental Reflex 2 Frame Warp. Requires ForgeFrameGen.",
        dependencies=["BepInEx-BepInExPack_GTFO-3.2.4", "NAinfini-ForgeCore-1.2.0", "NAinfini-ForgeFrameGen-1.2.0"])
    (out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    (out / "README.md").write_text(README, encoding="utf-8")
    (out / "CHANGELOG.md").write_text("# 1.2.7 — Integrated native modules\n\n- Directly link XeFG and WarpInput source into the native DirectX bridge, reducing the package from 9 DLLs to 7.\n- Keep Intel, NVIDIA and MFG Unlocker runtime libraries separate and reuse the official ForgeCore/ForgeFrameGen dependencies.\n- Preserve FG modes, latency telemetry, input timing, and experimental Frame Warp.\n\n# 1.2.6\n\n- ForgeFrameGen Extended branding and dark metallic icon.\n\n# 1.2.5\n\n- Removed binary delta reconstruction after the original Community submission was declined for binary delta and native code review complexity. Complete DLLs now ship directly; native code remains subject to review.\n", encoding="utf-8")
    (community / "ForgeFrameGen.Extended.runtime.json").write_text(json.dumps({
        "version": VERSION,
        "native": "ForgeFrameGen.Native.dll",
        "source": SOURCE,
        "integrated_modules": ["XeFG", "WarpInput"]
    }, indent=2) + "\n", encoding="utf-8")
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
