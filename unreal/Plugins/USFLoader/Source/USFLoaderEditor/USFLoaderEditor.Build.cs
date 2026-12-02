using UnrealBuildTool;
using System.IO;

public class USFLoaderEditor : ModuleRules
{
    public USFLoaderEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivatePCHHeaderFile = "Private/USFLoaderEditorPCH.h";
        CppStandard = CppStandardVersion.Latest;
        MinCpuArchX64 = MinimumCpuArchitectureX64.AVX2;
        string repositoryRoot = Target.ProjectFile!.Directory.ParentDirectory!.FullName;
        ExtraRootPath = ("IojRepository", repositoryRoot);
        PrivateIncludePaths.Add(Path.Combine(repositoryRoot, "native", "core", "include"));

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
            "CQTest",
            "GraphEditor",
            "RenderCore",
            "RHI",
            "UnrealEd",
            "USFLoader",
        });
    }
}
