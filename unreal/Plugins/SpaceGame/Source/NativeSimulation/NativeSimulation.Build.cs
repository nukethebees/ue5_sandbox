using System;
using System.IO;
using UnrealBuildTool;

public class NativeSimulation : ModuleRules
{
    public NativeSimulation(ReadOnlyTargetRules Target) : base(Target)
    {
        Type = ModuleType.External;

        PublicDependencyModuleNames.AddRange(new string[]
        {
            "NativeLevels",
            "NativeOneTBB",
            "SandboxCore",
        });

        if (Target.Platform != UnrealTargetPlatform.Win64 ||
            Target.Architecture != UnrealArch.X64 ||
            Target.bUseStaticCRT ||
            (Target.Configuration == UnrealTargetConfiguration.Debug &&
             Target.bDebugBuildsActuallyUseDebugCRT))
        {
            throw new BuildException(
                "NativeSimulation requires Win64 x64 with the dynamic release CRT.");
        }

        string repositoryRoot = Target.ProjectFile!.Directory.ParentDirectory!.FullName;
        string nativeToolchain =
            Environment.GetEnvironmentVariable("IOJ_NATIVE_TOOLCHAIN") ?? "clang-cl";
        PublicSystemIncludePaths.Add(
            Path.Combine(repositoryRoot, "native", "simulation", "include"));
        PublicSystemIncludePaths.Add(
            Path.Combine(repositoryRoot, "native", "profiling", "include"));

        if (!Target.bGenerateProjectFiles)
        {
            string[] nativeLibraries = new string[]
            {
                Path.Combine(
                    repositoryRoot,
                    "out",
                    "native-libs",
                    "Simulation",
                    nativeToolchain,
                    Target.Platform.ToString(),
                    Target.Configuration.ToString(),
                    "SandboxNativeSimulation.lib"),
                Path.Combine(repositoryRoot, "out", "native-libs", "Highway", nativeToolchain,
                    Target.Platform.ToString(), Target.Configuration.ToString(), "hwy.lib"),
                Path.Combine(
                    repositoryRoot,
                    "out",
                    "native-libs",
                    "Core",
                    nativeToolchain,
                    Target.Platform.ToString(),
                    Target.Configuration.ToString(),
                    "SandboxNativeCore.lib"),
            };

            foreach (string nativeLibrary in nativeLibraries)
            {
                if (!File.Exists(nativeLibrary))
                {
                    throw new BuildException(
                        "NativeSimulation expected a CMake-built native library at '{0}'. " +
                        "Build Unreal targets through a repository CMake workflow.",
                        nativeLibrary);
                }

                PublicAdditionalLibraries.Add(nativeLibrary);
                ExternalDependencies.Add(nativeLibrary);
            }

            bool withTracy = Target.Name == "SandboxBenchmarking" ||
                             Target.Configuration == UnrealTargetConfiguration.Debug ||
                             Target.Configuration == UnrealTargetConfiguration.DebugGame ||
                             Target.Configuration == UnrealTargetConfiguration.Development;
            if (withTracy)
            {
                string tracyDirectory = Path.Combine(
                    repositoryRoot,
                    "out",
                    "native-libs",
                    "Tracy",
                    nativeToolchain,
                    Target.Platform.ToString(),
                    Target.Configuration.ToString());
                string tracyLibrary = Path.Combine(tracyDirectory, "SandboxTracyClient.lib");
                string tracyRuntime = Path.Combine(tracyDirectory, "SandboxTracyClient.dll");
                if (!File.Exists(tracyLibrary) || !File.Exists(tracyRuntime))
                {
                    throw new BuildException(
                        "NativeSimulation expected the CMake-built Tracy library and runtime under '{0}'. " +
                        "Build Unreal targets through a repository CMake workflow.",
                        tracyDirectory);
                }

                PublicAdditionalLibraries.Add(tracyLibrary);
                PublicDelayLoadDLLs.Add("SandboxTracyClient.dll");
                RuntimeDependencies.Add("$(TargetOutputDir)/SandboxTracyClient.dll", tracyRuntime);
                ExternalDependencies.Add(tracyLibrary);
                ExternalDependencies.Add(tracyRuntime);
            }
        }
    }
}
