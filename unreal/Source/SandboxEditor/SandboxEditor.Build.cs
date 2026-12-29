using UnrealBuildTool;

public class SandboxEditor : ModuleRules
{
    public SandboxEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivatePCHHeaderFile = "Private/SandboxEditorPCH.h";
        CppStandard = CppStandardVersion.Latest;
        MinCpuArchX64 = MinimumCpuArchitectureX64.AVX2;
        PublicIncludePaths.Add(ModuleDirectory);

        PublicDependencyModuleNames.AddRange(new string[]
        {
            "Core",
            "CoreUObject",
            "Engine",
            "Ioj",
        });

        PrivateDependencyModuleNames.AddRange(new string[]
        {
            "PhysicsCore",
            "SandboxCore",
            "SandboxCoreEngine",
            "Slate",
            "SlateCore",
            "SpaceGame",
            "SpaceGamePresentation",
            "ToolMenus",
        });
    }
}
