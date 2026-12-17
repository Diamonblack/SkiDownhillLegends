using UnrealBuildTool;

public class AlpinRacingTarget : TargetRules
{
    public AlpinRacingTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("AlpinRacing");
    }
}
