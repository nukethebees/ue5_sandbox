using UnrealBuildTool;
using System;
using System.IO;

public class SandboxEditor : ModuleRules
{
    public SandboxEditor(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivatePCHHeaderFile = "Private/SandboxEditorPCH.h";
        CppStandard = CppStandardVersion.Latest;
        MinCpuArchX64 = MinimumCpuArchitectureX64.AVX2;
        PublicIncludePaths.Add(ModuleDirectory);

        if (Target.Platform != UnrealTargetPlatform.Win64 ||
            Target.Architecture != UnrealArch.X64 ||
            Target.bUseStaticCRT ||
            (Target.Configuration == UnrealTargetConfiguration.Debug &&
             Target.bDebugBuildsActuallyUseDebugCRT))
        {
            throw new BuildException(
                "MaterialGen requires Win64 x64 with the dynamic release CRT.");
        }

        string repositoryRoot = Target.ProjectFile!.Directory.ParentDirectory!.FullName;
        string nativeToolchain = Environment.GetEnvironmentVariable("IOJ_NATIVE_TOOLCHAIN") ?? "clang-cl";
        string nativeMaterialGenRoot = Path.Combine(repositoryRoot, "native", "lispb", "material");
        string nativeMaterialGenLibrary = Path.Combine(
            repositoryRoot,
            "out",
            "native-libs",
            "MaterialGen",
            nativeToolchain,
            Target.Platform.ToString(),
            Target.Configuration.ToString(),
            "sandbox_material_gen.lib");
        PublicSystemIncludePaths.Add(Path.Combine(nativeMaterialGenRoot, "lib", "include"));
        PublicSystemIncludePaths.Add(Path.Combine(repositoryRoot, "native", "lispb", "include"));
        if (File.Exists(nativeMaterialGenLibrary))
        {
            PublicAdditionalLibraries.Add(nativeMaterialGenLibrary);
        }
        else
        {
            PublicSystemLibraryPaths.Add(Path.GetDirectoryName(nativeMaterialGenLibrary)!);
            PublicSystemLibraries.Add(Path.GetFileName(nativeMaterialGenLibrary));
        }

        // Core dependencies
        PublicDependencyModuleNames.AddRange(new string[]
        {
            "SandboxCore",
            "NativeLevelAuthoring",
            "NativePresentation",
            "NativeSimulation",
            "Core",
            "CoreUObject",
            "Engine",
            "UMG",
            "UMGEditor",
            "UnrealEd", // Must be public for class inheritance
            "EditorFramework" // Required by UnrealEd, must be public
        });

        // Editor-specific dependencies
        PrivateDependencyModuleNames.AddRange(new string[]
        {
            "AssetRegistry", // For scanning data assets
            "AssetTools",
            "AudioEditor",
            "BlueprintEditorLibrary",
            "BlueprintGraph", // Required by UnrealEd
            "DesktopPlatform",
            "EditorSubsystem",
            "EditorStyle",
            "EditorWidgets",
            "EngineSettings", // Engine configuration access
            "GraphEditor",
            "LevelEditor",
            "MaterialEditor",
            "PropertyEditor",
            "RenderCore", // Often needed for material nodes
            "RHI",
            "Sandbox", // Reference to runtime module
            "SandboxGameShared",
            "NativeProfiles",
            "SandboxUI",
            "SandboxShaders",
            "SpaceGame",
            "SpaceGameSimulation",
            "SpaceGamePresentation",
            "SpaceGameS7",
            "Slate",
            "SlateCore",
            "SlateIM",
            "SlateRHIRenderer",
            "InputCore", // For SNumericVectorInputBox 
            "ImageCore",
            "ToolWidgets",
            "ToolMenus", // For editor toolbar buttons
            "TypedElementRuntime",
            "WorkspaceMenuStructure",
        });
    }
}
