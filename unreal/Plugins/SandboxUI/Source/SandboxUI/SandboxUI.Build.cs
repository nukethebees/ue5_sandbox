using UnrealBuildTool;

public class SandboxUI : ModuleRules
{
    public SandboxUI(ReadOnlyTargetRules Target) : base(Target)
    {
        ExtraRootPath = ("IojRepository", Target.ProjectFile!.Directory.ParentDirectory!.FullName);

        bAllowUETypesInNamespaces = true;
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivatePCHHeaderFile = "Private/SandboxUIPCH.h";
        CppStandard = CppStandardVersion.Latest;
        MinCpuArchX64 = MinimumCpuArchitectureX64.AVX2;

        PublicDependencyModuleNames.AddRange(new string[]
        {
            "Core",
            "CoreUObject",
            "InputCore",
            "SandboxCore",
            "NativeUI",
            "Slate",
            "SlateCore",
        });

        PrivateDependencyModuleNames.AddRange(new string[]
        {
            "Engine",
            "Projects",
            "RenderCore",
            "RHI",
        });
    }
}
