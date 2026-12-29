using UnrealBuildTool;

public class SandboxEditorTests : ModuleRules
{
    public SandboxEditorTests(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivatePCHHeaderFile = "Private/SandboxEditorTestsPCH.h";
        CppStandard = CppStandardVersion.Latest;
        MinCpuArchX64 = MinimumCpuArchitectureX64.AVX2;

        PrivateDependencyModuleNames.AddRange(new string[]
        {
            "SandboxEditor",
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
