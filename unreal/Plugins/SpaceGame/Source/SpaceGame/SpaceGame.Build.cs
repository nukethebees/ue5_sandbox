using UnrealBuildTool;
using System.IO;

public class SpaceGame : ModuleRules
{
    public SpaceGame(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivatePCHHeaderFile = "Private/SpaceGamePCH.h";
        CppStandard = CppStandardVersion.Latest;
        bAllowUETypesInNamespaces = true;
        MinCpuArchX64 = MinimumCpuArchitectureX64.AVX2;

        PublicDependencyModuleNames.AddRange(new string[]
        {
            "SpaceGameSimulation",
            "SpaceGamePresentation",
            "SandboxCore",
            "SandboxCoreEngine",
            "SandboxGameShared",
            "SandboxISMC",
            "SandboxShaders",
            "NativeLevels",
            "NativeProfiles",
            "NativePresentation",
            "SandboxUI",
            "Core",
            "CoreUObject",
            "DeveloperSettings",
            "Engine",
            "GameplayTags",
            "InputCore",
            "RenderCore",
            "SlateCore",
            "SpaceGameRendering",
            "UMG",
        });

        PrivateDependencyModuleNames.AddRange(new string[]
        {
            "ApplicationCore",
            "Niagara",
            "Slate",
            "TraceLog",
            "Projects",
        });

        string hiveIconDirectory = Path.Combine(PluginDirectory, "Resources", "UI", "Hive");
        foreach (string hiveIcon in Directory.GetFiles(hiveIconDirectory, "*.svg"))
        {
            RuntimeDependencies.Add(hiveIcon);
        }

        string repositoryRoot = Target.ProjectFile!.Directory.ParentDirectory!.FullName;
        ExtraRootPath = ("IojRepository", repositoryRoot);
        PublicIncludePaths.Add(Path.Combine(repositoryRoot, "native", "player", "include"));

        if (Target.Type == TargetType.Game)
        {
            PrivateDefinitions.Add("IOJ_PLAYER_EXPORTS");
            PrivateDependencyModuleNames.Add("UELibrary");
        }

        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "NativeSimulation" });
        }
    }
}
