using System;
using System.IO;
using UnrealBuildTool;

public class NativePresentation : ModuleRules
{
    public NativePresentation(ReadOnlyTargetRules Target) : base(Target)
    {
        Type = ModuleType.External;
        PublicDependencyModuleNames.AddRange(new string[] { "SandboxCore", "NativeLevels", "NativeOneTBB", "NativeUI" });
        string repositoryRoot = Target.ProjectFile!.Directory.ParentDirectory!.FullName;
        string nativeToolchain = Environment.GetEnvironmentVariable("IOJ_NATIVE_TOOLCHAIN") ?? "clang-cl";
        PublicSystemIncludePaths.Add(Path.Combine(repositoryRoot, "native", "presentation", "include"));
        PublicSystemIncludePaths.Add(Path.Combine(repositoryRoot, "native", "presentation", "lib", "include"));
        PublicSystemIncludePaths.Add(Path.Combine(repositoryRoot, "native", "gfx", "lib", "include"));
        if (!Target.bGenerateProjectFiles)
        {
            string libraryPath = Path.Combine(repositoryRoot, "out", "native-libs", "Presentation", nativeToolchain,
                Target.Platform.ToString(), Target.Configuration.ToString(), "native-presentation.lib");
            if (!File.Exists(libraryPath))
            {
                throw new BuildException("NativePresentation expected '{0}'. Build through the repository CMake workflow.", libraryPath);
            }
            PublicAdditionalLibraries.Add(libraryPath);
            ExternalDependencies.Add(libraryPath);
        }
    }
}
