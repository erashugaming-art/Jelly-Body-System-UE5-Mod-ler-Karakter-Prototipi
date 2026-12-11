using UnrealBuildTool;
public class JellyBodySystemTarget : TargetRules
{
    public JellyBodySystemTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        ExtraModuleNames.Add("JellyBodySystem");
    }
}
