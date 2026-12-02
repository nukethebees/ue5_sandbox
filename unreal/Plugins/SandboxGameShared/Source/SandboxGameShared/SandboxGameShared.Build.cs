using UnrealBuildTool;

public class SandboxGameShared : ModuleRules
{
    public SandboxGameShared(ReadOnlyTargetRules Target) : base(Target)
    {
        ExtraRootPath = ("IojRepository", Target.ProjectFile!.Directory.ParentDirectory!.FullName);

        bAllowUETypesInNamespaces = true;
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivatePCHHeaderFile = "Private/SandboxGameSharedPCH.h";
        CppStandard = CppStandardVersion.Latest;
        MinCpuArchX64 = MinimumCpuArchitectureX64.AVX2;

        PublicDependencyModuleNames.AddRange(new string[]
        {
            "SandboxCore",
            "SandboxCoreEngine",
            "Core",
            "CoreUObject",
            "DeveloperSettings",
            "Engine",
            "Niagara",
            "Slate",
            "SlateCore",
            "UMG",
        });

        PrivateDependencyModuleNames.AddRange(new string[]
        {
            "AssetRegistry",
        });
    }
}
