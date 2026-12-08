using UnrealBuildTool;

[SupportedPlatforms("Win64")]
public class SandboxBenchmarkingTarget : SandboxTarget
{
    public SandboxBenchmarkingTarget(TargetInfo Target) : base(Target)
    {
        bUseLoggingInShipping = true;
        bAllowProfileGPUInShipping = true;
    }
}
