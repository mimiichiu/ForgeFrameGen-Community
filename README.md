# ForgeFrameGen Community

Unofficial GTFO graphics extension derived from NAinfini's [ForgeFrameGen](https://github.com/NAinfini/GTFO-Forge-Mods). It adds XeFG, experimental Reflex 2 Frame Warp, extended frame telemetry and input integration. Version 1.2.5 ships complete compiled DLLs. This repository contains the source of the community runtime and its build tools. Earlier binary packages are historical builds.

## Build

Windows x64, Visual Studio 2022 C++ tools, CMake 3.20+, PowerShell 7, Python and .NET 6+ SDK are required. Use a GTFO BepInEx IL2CPP profile with generated interop assemblies and ForgeCore installed.

Set `GTFO_BEPINEX_PATH` to the profile's BepInEx directory and run:

```powershell
dotnet build ForgeFrameGen/ForgeFrameGen.csproj -c Release
```

The build script obtains pinned SDK files from upstream repositories and checks SHA-256. Optional Intel and NVIDIA proprietary runtime files must be obtained separately under their applicable terms. See ForgeFrameGen/tools/build_native.ps1 for optional environment variables. ForgeFrameGen/tools/package_community.py packages complete compiled DLLs and explicitly supplied licensed release assets. The bootstrap checks the official 1.2.0 dependency hashes, copies the full DLLs into the runtime cache and selects the community implementation using Harmony. It performs no binary delta reconstruction.

The source includes the mouse-input DLL and preloader. The independent high-refresh presentation experiment is excluded from the build. The community implementation replaces the upstream plugin registration at runtime and continues to depend on its SDK libraries. The upstream ForgeCore and ForgeFrameGen packages remain separate runtime dependencies.

## Licensing and credits

Original ForgeFrameGen code is MIT-licensed, copyright NAinfini. Community modifications are MIT-licensed. See LICENSE, ForgeFrameGen/NOTICE and the licences beside vendor code. Thanks to NAinfini, dashdogy, Xander Frangos, chasmlol, JeanueOW, NVIDIA, AMD and Intel. SDKs have their respective terms. This repository contains source and the MIT-licensed NVAPI static import library; proprietary runtime DLLs and game data are not included.

AI-assisted development was used. Experimental modes and GPU compatibility require testing. This project is independent of the upstream authors and hardware vendors.
