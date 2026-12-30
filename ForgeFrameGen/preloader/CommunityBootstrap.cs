using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.IO.Compression;
using System.Security.Cryptography;
using System.Runtime.InteropServices;
using BepInEx;
using HarmonyLib;
using BepInEx.Unity.IL2CPP;

namespace ForgeFrameGen;

internal static class CommunityBootstrap
{
    internal static string? RuntimeFolder;
    private static Assembly? _implementation;
    private static readonly string[] Shared = { "amd_fidelityfx_framegeneration_dx12.dll", "amd_fidelityfx_loader_dx12.dll", "amd_fidelityfx_upscaler_dx12.dll", "nvngx_dlss.dll", "nvngx_dlssg.dll", "sl.common.dll", "sl.dlss_g.dll", "sl.interposer.dll", "sl.pcl.dll", "sl.reflex.dll" };
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] private static extern bool CreateHardLink(string file, string existing, IntPtr unused);
    internal static void Prepare()
    {
        var log = BepInEx.Logging.Logger.CreateLogSource("ForgeFrameGen.Community");
        var directory = Path.Combine(Paths.PluginPath, "ForgeFrameGen-Community");
        var original = Directory.GetFiles(Paths.PluginPath, "ForgeFrameGen.dll", SearchOption.AllDirectories).Single();
        var upstream = Path.GetDirectoryName(original)!;
        var patch = Directory.GetFiles(Path.Combine(Paths.BepInExRootPath, "patchers"), "ForgeFrameGen.Preloader.dll", SearchOption.AllDirectories).Single();
        var runtime = Path.Combine(Paths.BepInExRootPath, "cache", "ForgeFrameGen-Community");
        Directory.CreateDirectory(runtime);
        Apply(original, Path.Combine(directory, "managed.delta.gz"), Path.Combine(runtime, "ForgeFrameGen.Community.Runtime.dll"));
        Apply(Path.Combine(upstream, "ForgeFrameGen.Native.dll"), Path.Combine(directory, "native.delta.gz"), Path.Combine(runtime, "ForgeFrameGen.Native.dll"));
        foreach (string file in Shared) Link(Path.Combine(upstream, file), Path.Combine(runtime, file));
        foreach (string file in new[] { "ForgeFrameGen.XeFG.dll", "ForgeFrameGen.WarpInput.dll", "MFGUnlocker.dll", "libxell.dll", "libxess_fg.dll", "nvngx_latewarp.dll" })
        {
            string source = Path.Combine(directory, file), dest = Path.Combine(runtime, file);
            if (File.Exists(source)) Link(source, dest); else if (File.Exists(dest)) File.Delete(dest);
        }
        Directory.CreateDirectory(Path.Combine(runtime, "lang"));
        foreach (var source in Directory.GetFiles(Path.Combine(directory, "lang"))) Link(source, Path.Combine(runtime, "lang", Path.GetFileName(source)));
        var upstreamPatcher = Assembly.LoadFrom(patch).GetType("ForgeFrameGen.Preloader", true)!;
        var harmony = new Harmony("Community.ForgeFrameGen.Bootstrap");
        harmony.Patch(AccessTools.Method(upstreamPatcher, "Initialize"), prefix: new HarmonyMethod(typeof(CommunityBootstrap), nameof(SkipOriginal)));
        harmony.Patch(AccessTools.Method(typeof(IL2CPPChainloader), "LoadPlugin"), prefix: new HarmonyMethod(typeof(CommunityBootstrap), nameof(SelectImplementation)));
        RuntimeFolder = runtime;
        log.LogInfo("Community extension prepared from installed official ForgeFrameGen; original files unchanged.");
    }
    private static bool SkipOriginal() => RuntimeFolder == null;
    private static void SelectImplementation(PluginInfo pluginInfo, ref Assembly pluginAssembly)
    {
        if (RuntimeFolder == null || pluginInfo.Metadata.GUID != "NAinfini.ForgeFrameGen") return;
        _implementation ??= Assembly.LoadFrom(Path.Combine(RuntimeFolder, "ForgeFrameGen.Community.Runtime.dll"));
        pluginAssembly = _implementation;
        AccessTools.Property(typeof(PluginInfo), "Location").SetValue(pluginInfo, _implementation.Location);
    }
    private static void Link(string source, string target)
    {
        if (!File.Exists(source)) throw new FileNotFoundException(source);
        if (File.Exists(target)) File.Delete(target);
        if (!CreateHardLink(target, source, IntPtr.Zero)) File.Copy(source, target);
    }
    private static void Apply(string original, string delta, string target)
    {
        var input = File.ReadAllBytes(original);
        using var reader = new BinaryReader(new GZipStream(File.OpenRead(delta), CompressionMode.Decompress));
        if (!SHA256.HashData(input).SequenceEqual(reader.ReadBytes(32))) throw new InvalidDataException("Unsupported original ForgeFrameGen version: " + original);
        var expected = reader.ReadBytes(32);
        using var output = new MemoryStream();
        while (true)
        {
            int kind = reader.ReadByte();
            if (kind == 0) break;
            int length = reader.ReadInt32();
            if (length < 0 || length > 16 * 1024 * 1024) throw new InvalidDataException("Invalid patch length");
            if (kind == 1) output.Write(input, reader.ReadInt32(), length);
            else if (kind == 2) { var data = reader.ReadBytes(length); if (data.Length != length) throw new EndOfStreamException(); output.Write(data); }
            else throw new InvalidDataException("Invalid patch operation");
        }
        var result = output.ToArray();
        if (!SHA256.HashData(result).SequenceEqual(expected)) throw new InvalidDataException("Community patch checksum mismatch");
        File.WriteAllBytes(target + ".tmp", result);
        File.Move(target + ".tmp", target, true);
    }
}
