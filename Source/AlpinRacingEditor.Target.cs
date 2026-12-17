using UnrealBuildTool;

public class AlpinRacingEditorTarget : TargetRules
{
    public AlpinRacingEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("AlpinRacing");
    }
}
