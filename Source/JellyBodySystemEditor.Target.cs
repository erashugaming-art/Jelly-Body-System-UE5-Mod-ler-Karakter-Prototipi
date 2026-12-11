using UnrealBuildTool;
public class JellyBodySystemEditorTarget : TargetRules
{
    public JellyBodySystemEditorTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Editor;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.AddRange(new[] { "JellyBodySystem", "JellyBodySystemGraphTools" });
    }
}

