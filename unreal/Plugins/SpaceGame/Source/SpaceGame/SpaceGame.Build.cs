using UnrealBuildTool;
using System.IO;

public class SpaceGame : ModuleRules
{
    public SpaceGame(ReadOnlyTargetRules Target) : base(Target)
    {
        ExtraRootPath = ("IojRepository", Target.ProjectFile!.Directory.ParentDirectory!.FullName);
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
            "Ioj",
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

        if (Target.Type == TargetType.Game)
        {
            PrivateDefinitions.Add("IOJ_GAME_EXPORTS");
            PrivateDependencyModuleNames.Add("UELibrary");
        }

        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.Add("UnrealEd");
        }
    }
}
