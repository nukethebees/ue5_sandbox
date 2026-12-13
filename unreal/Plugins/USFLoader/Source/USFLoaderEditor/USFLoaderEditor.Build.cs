using UnrealBuildTool;

public class USFLoaderEditor : ModuleRules
{
    public USFLoaderEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivatePCHHeaderFile = "Private/USFLoaderEditorPCH.h";
        CppStandard = CppStandardVersion.Latest;
        MinCpuArchX64 = MinimumCpuArchitectureX64.AVX2;

        PublicDependencyModuleNames.AddRange(new string[]
        {
            "Core",
            "CoreUObject",
            "Engine",
            "MaterialEditor",
            "Slate",
            "SlateCore",
        });

        PrivateDependencyModuleNames.AddRange(new string[]
        {
            "Ioj",
            "CQTest",
            "GraphEditor",
            "RenderCore",
            "RHI",
            "UnrealEd",
            "USFLoader",
        });
    }
}
