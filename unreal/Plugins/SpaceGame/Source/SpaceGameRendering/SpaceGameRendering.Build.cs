using UnrealBuildTool;

public class SpaceGameRendering : ModuleRules
{
    public SpaceGameRendering(ReadOnlyTargetRules Target) : base(Target)
    {
        ExtraRootPath = ("IojRepository", Target.ProjectFile!.Directory.ParentDirectory!.FullName);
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
