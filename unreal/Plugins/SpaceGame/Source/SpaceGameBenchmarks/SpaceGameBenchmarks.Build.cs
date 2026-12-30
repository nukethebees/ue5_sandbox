using UnrealBuildTool;

public class SpaceGameBenchmarks : ModuleRules
{
    public SpaceGameBenchmarks(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivatePCHHeaderFile = "Private/SpaceGameBenchmarksPCH.h";
        CppStandard = CppStandardVersion.Latest;
        MinCpuArchX64 = MinimumCpuArchitectureX64.AVX2;

        PrivateDependencyModuleNames.AddRange(new string[]
        {
            "Ioj",
            "SpaceGameRendering",
            "Core",
            "CoreUObject",
            "Engine",
            "UnrealEd",
            "CQTest",
            "RenderCore",
            "RHI",
        });
    }
}
