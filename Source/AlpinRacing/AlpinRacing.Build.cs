using UnrealBuildTool;

public class AlpinRacing : ModuleRules
{
    public AlpinRacing(ReadOnlyTargetRules Target) : base(Target)
    {
        if(Target.Platform==UnrealTargetPlatform.Win64)PublicSystemLibraries.Add("Crypt32.lib");
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.Add("RHI");
        PublicDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "InputCore", "Slate", "SlateCore", "HTTP", "Json", "ProceduralMeshComponent"
        });
    }
}
