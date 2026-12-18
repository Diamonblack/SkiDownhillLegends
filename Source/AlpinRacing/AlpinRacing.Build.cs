using UnrealBuildTool;

public class AlpinRacing : ModuleRules
{
    public AlpinRacing(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "InputCore", "SlateCore", "HTTP", "Json", "ProceduralMeshComponent"
        });
    }
}
