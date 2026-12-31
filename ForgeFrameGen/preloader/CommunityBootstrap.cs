using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Security.Cryptography;
using BepInEx;
using HarmonyLib;
using BepInEx.Unity.IL2CPP;

namespace ForgeFrameGen;

/// <summary>Loads the community build as ordinary, complete DLLs. The upstream
/// package supplies its approved SDK libraries and original plugin registration.
/// No original assembly is rewritten on disk and no binary delta is applied.</summary>
internal static class CommunityBootstrap
{
    internal static string? RuntimeFolder;
    private static Assembly? _implementation;
    private const string ManagedFile = "ForgeFrameGen.Community.Runtime.dll";
    private const string ExpectedUpstreamManaged = "32419111012FFD5E49F227CB7FF836FD252FABC46876E1ADEFB4EB3D48061590";
    private const string ExpectedUpstreamNative = "7049C2739E9B7503AA0C15D4E842DDC6BC28CFDE9496CCA93570038D91D27DEF";
    private static readonly string[] Shared =
    {
        "amd_fidelityfx_framegeneration_dx12.dll", "amd_fidelityfx_loader_dx12.dll",
        "amd_fidelityfx_upscaler_dx12.dll", "nvngx_dlss.dll", "nvngx_dlssg.dll",
        "sl.common.dll", "sl.dlss_g.dll", "sl.interposer.dll", "sl.pcl.dll", "sl.reflex.dll"
    };
    private static readonly string[] RequiredCommunity = { PackageFiles.NativeFile, "ForgeFrameGen.XeFG.dll", "ForgeFrameGen.WarpInput.dll" };
    private static readonly string[] OptionalCommunity = { "MFGUnlocker.dll", "libxell.dll", "libxess_fg.dll", "nvngx_latewarp.dll" };

    internal static void Prepare()
    {
        if (RuntimeFolder != null) return;
        var log = BepInEx.Logging.Logger.CreateLogSource("ForgeFrameGen.Community");
        var patchers = Path.Combine(Paths.BepInExRootPath, "patchers");
        var managed = Directory.GetFiles(patchers, ManagedFile, SearchOption.AllDirectories).Single();
        var directory = Directory.GetFiles(Paths.PluginPath, "ForgeFrameGen.XeFG.dll", SearchOption.AllDirectories)
            .Select(file => Path.GetDirectoryName(file)!)
            .Where(folder => File.Exists(Path.Combine(folder, PackageFiles.NativeFile)))
            .Single();
        var original = Directory.GetFiles(Paths.PluginPath, "ForgeFrameGen.dll", SearchOption.AllDirectories).Single();
        var upstream = Path.GetDirectoryName(original)!;
        // Exact upstream version guard: the full community build uses the SDKs
        // supplied with this known version of the official dependency.
        Verify(original, ExpectedUpstreamManaged);
        Verify(Path.Combine(upstream, PackageFiles.NativeFile), ExpectedUpstreamNative);
        var patch = Directory.GetFiles(patchers, "ForgeFrameGen.Preloader.dll", SearchOption.AllDirectories).Single();
        var runtime = Path.Combine(Paths.BepInExRootPath, "cache", "ForgeFrameGen-Community", "full-runtime");
        Directory.CreateDirectory(runtime);
        Copy(managed, Path.Combine(runtime, ManagedFile));
        foreach (string file in Shared) Copy(Path.Combine(upstream, file), Path.Combine(runtime, file));
        foreach (string file in RequiredCommunity) Copy(Path.Combine(directory, file), Path.Combine(runtime, file));
        foreach (string file in OptionalCommunity)
        {
            string source = Path.Combine(directory, file), destination = Path.Combine(runtime, file);
            if (File.Exists(source)) Copy(source, destination);
            else if (File.Exists(destination)) File.Delete(destination);
        }
        Directory.CreateDirectory(Path.Combine(runtime, "lang"));
        foreach (string source in Directory.GetFiles(Path.Combine(directory, "lang"), "*.forge"))
            Copy(source, Path.Combine(runtime, "lang", Path.GetFileName(source)));

        var upstreamPatcher = Assembly.LoadFrom(patch).GetType("ForgeFrameGen.Preloader", true)!;
        var initialize = AccessTools.Method(upstreamPatcher, "Initialize") ?? throw new MissingMethodException("Upstream preloader Initialize");
        var loadPlugin = AccessTools.Method(typeof(IL2CPPChainloader), "LoadPlugin") ?? throw new MissingMethodException("BepInEx LoadPlugin");
        var harmony = new Harmony("Community.ForgeFrameGen.Bootstrap");
        try
        {
            harmony.Patch(initialize, prefix: new HarmonyMethod(typeof(CommunityBootstrap), nameof(SkipOriginal)));
            harmony.Patch(loadPlugin, prefix: new HarmonyMethod(typeof(CommunityBootstrap), nameof(SelectImplementation)));
            RuntimeFolder = runtime;
            log.LogInfo("Community full DLL runtime prepared. Original ForgeFrameGen files stay intact; no binary deltas used.");
        }
        catch
        {
            harmony.UnpatchSelf();
            throw;
        }
    }

    private static bool SkipOriginal() => RuntimeFolder == null;

    private static void SelectImplementation(PluginInfo pluginInfo, ref Assembly pluginAssembly)
    {
        if (RuntimeFolder == null || pluginInfo.Metadata.GUID != PackageFiles.PluginId) return;
        _implementation ??= Assembly.LoadFrom(Path.Combine(RuntimeFolder, ManagedFile));
        pluginAssembly = _implementation;
        AccessTools.Property(typeof(PluginInfo), "Location").SetValue(pluginInfo, _implementation.Location);
    }

    private static void Verify(string file, string expected)
    {
        if (!File.Exists(file) || !string.Equals(Convert.ToHexString(SHA256.HashData(File.ReadAllBytes(file))), expected, StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException("Unsupported official ForgeFrameGen version. Install 1.2.0: " + file);
    }

    private static void Copy(string source, string destination)
    {
        if (!File.Exists(source)) throw new FileNotFoundException(source);
        File.Copy(source, destination, true);
    }
}
