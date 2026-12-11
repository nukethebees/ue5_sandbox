using UnrealBuildTool;
using System.IO;

public class SandboxShaders : ModuleRules
{
    public SandboxShaders(ReadOnlyTargetRules Target) : base(Target)
    {
        string repositoryRoot = Target.ProjectFile!.Directory.ParentDirectory!.FullName;
        ExtraRootPath = ("IojRepository", repositoryRoot);
        PublicSystemIncludePaths.Add(Path.Combine(repositoryRoot, "native", "gfx", "lib", "include"));
        bAllowUETypesInNamespaces = true;
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivatePCHHeaderFile = "Private/SandboxShadersPCH.h";
        CppStandard = CppStandardVersion.Latest;
        MinCpuArchX64 = MinimumCpuArchitectureX64.AVX2;

        PublicDependencyModuleNames.AddRange(new string[]
        {
            "Core",
            "CoreUObject",
            "Engine",
            "SandboxCore",
            "NativeLevels",
        });

        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.Add("NativeLevelAuthoring");
        }

        PrivateDependencyModuleNames.AddRange(new string[]
        {
            "Projects",
            "RenderCore",
            "Renderer",
            "RHI",
        });
    }
}
