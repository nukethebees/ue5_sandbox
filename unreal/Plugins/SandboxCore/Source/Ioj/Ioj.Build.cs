using System.IO;
using UnrealBuildTool;

public class Ioj : ModuleRules
{
    public Ioj(ReadOnlyTargetRules Target) : base(Target)
    {
        Type = ModuleType.External;
        if (Target.Platform != UnrealTargetPlatform.Win64 ||
            Target.Architecture != UnrealArch.X64 ||
            Target.bUseStaticCRT ||
            (Target.Configuration == UnrealTargetConfiguration.Debug &&
             Target.bDebugBuildsActuallyUseDebugCRT))
        {
            throw new BuildException("Ioj requires Win64 x64 with the dynamic release CRT.");
        }

        string root = Target.ProjectFile!.Directory.ParentDirectory!.FullName;
        ExtraRootPath = ("IojRepository", root);
        string source = Path.Combine(root, "ioj");
        foreach (string subsystem in new[]
        {
            "app", "core", "gfx", "ismc", "level_authoring", "levels", "lispb",
            "presentation", "presentation/bridge", "profiles", "profiling", "s7/data",
            "s7/runtime", "sbx_mimalloc", "simulation", "ui"
        })
        {
            PublicSystemIncludePaths.Add(Path.Combine(source, subsystem, "include"));
        }
        if (Target.bBuildEditor)
        {
            PublicSystemIncludePaths.Add(Path.Combine(source, "lispb", "material", "include"));
        }

        bool debugTbb = Target.Configuration == UnrealTargetConfiguration.Debug ||
                        Target.Configuration == UnrealTargetConfiguration.DebugGame;
        bool benchmarking = Target.Name == "SandboxBenchmarking";
        bool withTracy = benchmarking || debugTbb ||
                         Target.Configuration == UnrealTargetConfiguration.Development;
        PublicSystemIncludePaths.Add(Path.Combine(source, "third_party", "oneTBB", "include"));
        PublicDefinitions.Add("__TBB_NO_IMPLICIT_LINKAGE=1");
        PublicDefinitions.Add("TBB_USE_DEBUG=" + (debugTbb ? "1" : "0"));
        PublicDefinitions.Add("IOJ_SHIPPING=" + (Target.Configuration == UnrealTargetConfiguration.Shipping ? "1" : "0"));
        if (withTracy)
        {
            PublicSystemIncludePaths.Add(Path.Combine(source, "third_party", "tracy", "public"));
            PublicDefinitions.AddRange(new[]
            {
                "IOJ_WITH_TRACY", "TRACY_ENABLE", "TRACY_IMPORTS", "TRACY_MANUAL_LIFETIME",
                "TRACY_NO_BROADCAST", "TRACY_NO_CRASH_HANDLER", "TRACY_ON_DEMAND", "TRACY_ONLY_LOCALHOST"
            });
        }

        if (Target.bGenerateProjectFiles)
        {
            return;
        }

        string configuration = benchmarking ? "ShippingBenchmarking" : Target.Configuration.ToString();
        string output = Path.Combine(root, "out", "ioj", Target.Platform.ToString(), configuration);
        string RequireFile(string name)
        {
            string path = Path.Combine(output, name);
            if (!File.Exists(path))
            {
                throw new BuildException("Missing '{0}'. Build through the repository CMake workflow.", path);
            }
            ExternalDependencies.Add(path);
            return path;
        }

        void AddRuntime(string name)
        {
            PublicAdditionalLibraries.Add(RequireFile(name + ".lib"));
            RuntimeDependencies.Add("$(ProjectDir)/Binaries/Win64/" + name + ".dll", RequireFile(name + ".dll"));
        }

        PublicAdditionalLibraries.Add(RequireFile("ioj.lib"));
        PublicAdditionalLibraries.Add(RequireFile("hwy.lib"));
        AddRuntime("ioj-mimalloc");
        AddRuntime(debugTbb ? "SandboxTBB12_debug" : "SandboxTBB12");
        if (withTracy)
        {
            AddRuntime("SandboxTracyClient");
        }
    }
}
