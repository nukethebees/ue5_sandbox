// Copyright Epic Games, Inc. All Rights Reserved.

using System;
using System.IO;
using UnrealBuildTool;

public class Sandbox : ModuleRules
{
    public Sandbox(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivatePCHHeaderFile = "Private/SandboxPCH.h";
        CppStandard = CppStandardVersion.Latest;

        bAllowUETypesInNamespaces = true;

        MinCpuArchX64 = MinimumCpuArchitectureX64.AVX2;

        CppCompileWarningSettings.AmbiguousReversedOperatorWarningLevel = WarningLevel.Error;
        CppCompileWarningSettings.UnreachableCodeWarningLevel = WarningLevel.Error;

        PublicDependencyModuleNames.AddRange(new string[] {
            "SpaceGame", "SpaceGameSimulation", "SpaceGamePresentation",
            "SandboxGameShared",
            "SandboxCore",
            "NativePresentation",
            "SandboxCoreEngine",
            "Core",
            "CoreUObject",
            "Engine",
        });

        PrivateDependencyModuleNames.AddRange(new string[] {
            "DeveloperSettings",
            "InputCore",
            "Niagara",
            "Slate",
            "SlateCore",
            "TraceLog",
            "UMG",
            "SandboxUI",
        });

        if (Target.Type == TargetType.Game)
        {
            string scriptsRoot = Path.Combine(Target.ProjectFile!.Directory.ParentDirectory!.FullName, "LevelScripts");
            foreach (string script in Directory.EnumerateFiles(scriptsRoot, "*.scm", SearchOption.AllDirectories))
            {
                string relative = Path.GetRelativePath(scriptsRoot, script).Replace(Path.DirectorySeparatorChar, '/');
                if (!relative.Equals("Settings/user-settings.scm", StringComparison.OrdinalIgnoreCase) &&
                    !relative.Equals("Settings/preferences.scm", StringComparison.OrdinalIgnoreCase))
                {
                    RuntimeDependencies.Add("$(ProjectDir)/LevelScripts/" + relative, script, StagedFileType.NonUFS);
                }
            }
        }
    }
}
