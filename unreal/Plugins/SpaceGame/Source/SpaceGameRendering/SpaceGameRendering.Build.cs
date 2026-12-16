using System.IO;
using UnrealBuildTool;

public class SpaceGameRendering : ModuleRules
{
    public SpaceGameRendering(ReadOnlyTargetRules Target) : base(Target)
    {
        string root = Target.ProjectFile!.Directory.ParentDirectory!.FullName;
        ExtraRootPath = ("IojRepository", root);
        PrivateIncludePaths.Add(Path.Combine(root, "ioj", "third_party", "imgui"));
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivatePCHHeaderFile = "Private/SpaceGameRenderingPCH.h";
        CppStandard = CppStandardVersion.Latest;
        bAllowUETypesInNamespaces = true;
        MinCpuArchX64 = MinimumCpuArchitectureX64.AVX2;

        PublicDependencyModuleNames.AddRange(new string[]
        {
            "Core",
            "CoreUObject",
            "Engine",
            "Ioj",
        });

        PrivateDependencyModuleNames.AddRange(new string[]
        {
            "Projects",
            "RenderCore",
            "RHI",
            "SandboxCore",
        });
    }
}
