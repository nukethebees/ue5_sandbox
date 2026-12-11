// Copyright Epic Games, Inc. All Rights Reserved.

using Microsoft.Extensions.Logging;
using System;
using System.IO;
using UnrealBuildTool;

public class SandboxCore : ModuleRules
{
    public SandboxCore(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;
        CppStandard = CppStandardVersion.Latest;
        MinCpuArchX64 = MinimumCpuArchitectureX64.AVX2;
        PublicDependencyModuleNames.AddRange(
            new string[]
            {
                "Core",
                "NativeOneTBB",
            }
            );

        if (Target.Platform != UnrealTargetPlatform.Win64 ||
            Target.Architecture != UnrealArch.X64 ||
            Target.bUseStaticCRT ||
            (Target.Configuration == UnrealTargetConfiguration.Debug &&
             Target.bDebugBuildsActuallyUseDebugCRT))
        {
            throw new BuildException(
                "SandboxCore's native library requires Win64 x64 with the dynamic release CRT.");
        }

        string repositoryRoot = Target.ProjectFile!.Directory.ParentDirectory!.FullName;
        ExtraRootPath = ("IojRepository", repositoryRoot);
        string nativeToolchain = Environment.GetEnvironmentVariable("IOJ_NATIVE_TOOLCHAIN") ?? "clang-cl";
        PublicSystemIncludePaths.Add(Path.Combine(repositoryRoot, "native", "core", "include"));
        PublicSystemIncludePaths.Add(
            Path.Combine(repositoryRoot, "native", "profiling", "include"));

        if (!Target.bGenerateProjectFiles)
        {
            string nativeCoreLibrary = Path.Combine(
                repositoryRoot,
                "out",
                "native-libs",
                "Core",
                nativeToolchain,
                Target.Platform.ToString(),
                Target.Configuration.ToString(),
                "SandboxNativeCore.lib");
            if (!File.Exists(nativeCoreLibrary))
            {
                throw new BuildException(
                    "SandboxCore expected the CMake-built native core library at '{0}'. " +
                    "Build Unreal targets through a repository CMake workflow.",
                    nativeCoreLibrary);
            }
            PublicAdditionalLibraries.Add(nativeCoreLibrary);
            ExternalDependencies.Add(nativeCoreLibrary);

        }

        string includeDirectory = Path.Combine(repositoryRoot, "native", "sbx_mimalloc", "include");
        PublicSystemIncludePaths.Add(includeDirectory);
        if (!Target.bGenerateProjectFiles)
        {
            string libraryPath = Path.Combine(
                repositoryRoot,
                "out",
                "native-libs",
                "SbxMimalloc",
                nativeToolchain,
                Target.Platform.ToString(),
                Target.Configuration.ToString(),
                "SandboxMimalloc.lib");
            if (!File.Exists(libraryPath))
            {
                throw new BuildException(
                    "SandboxCore expected the private mimalloc library at '{0}'. " +
                    "Build Unreal targets through a repository CMake workflow.",
                    libraryPath);
            }
            PublicAdditionalLibraries.Add(libraryPath);
            ExternalDependencies.Add(libraryPath);
        }
        PublicSystemLibraries.AddRange(
            new string[]
            {
                "psapi.lib",
                "shell32.lib",
                "user32.lib",
                "bcrypt.lib",
            }
            );

        bool withTracy = Target.Name == "SandboxBenchmarking" ||
                         Target.Configuration == UnrealTargetConfiguration.Debug ||
                         Target.Configuration == UnrealTargetConfiguration.DebugGame ||
                         Target.Configuration == UnrealTargetConfiguration.Development;
        if (withTracy)
        {
            PublicSystemIncludePaths.Add(
                Path.Combine(repositoryRoot, "native", "third_party", "tracy", "public"));
            PublicDefinitions.AddRange(new string[]
            {
                "IOJ_WITH_TRACY",
                "TRACY_ENABLE",
                "TRACY_IMPORTS",
                "TRACY_MANUAL_LIFETIME",
                "TRACY_NO_BROADCAST",
                "TRACY_NO_CRASH_HANDLER",
                "TRACY_ON_DEMAND",
                "TRACY_ONLY_LOCALHOST",
            });
        }
        if (withTracy && !Target.bGenerateProjectFiles)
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
                    "SandboxCore expected the CMake-built Tracy library and runtime under '{0}'. " +
                    "Build Unreal targets through a repository CMake workflow.",
                    tracyDirectory);
            }

            PublicAdditionalLibraries.Add(tracyLibrary);
            RuntimeDependencies.Add("$(BinaryOutputDir)/SandboxTracyClient.dll", tracyRuntime);
            ExternalDependencies.Add(tracyLibrary);
            ExternalDependencies.Add(tracyRuntime);
        }
    }
}
