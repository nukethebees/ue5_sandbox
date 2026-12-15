using UnrealBuildTool;

public class SpaceGamePresentation : ModuleRules
{
    public SpaceGamePresentation(ReadOnlyTargetRules Target) : base(Target)
    {
        ExtraRootPath = ("IojRepository", Target.ProjectFile!.Directory.ParentDirectory!.FullName);

        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivatePCHHeaderFile = "Private/SpaceGamePresentationPCH.h";
        CppStandard = CppStandardVersion.Latest;
        bAllowUETypesInNamespaces = true;
        MinCpuArchX64 = MinimumCpuArchitectureX64.AVX2;
        PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "Ioj", "SpaceGameSimulation", "SandboxCore", "SandboxCoreEngine", "SandboxGameShared", "SandboxISMC", "SandboxShaders", "SpaceGameRendering", "DeveloperSettings" });
        PrivateDependencyModuleNames.AddRange(new string[] { "Niagara", "RenderCore", "RHI", "Projects" });
    }
}
