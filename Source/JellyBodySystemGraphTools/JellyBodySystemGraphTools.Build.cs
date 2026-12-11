using UnrealBuildTool;

public class JellyBodySystemGraphTools : ModuleRules
{
    public JellyBodySystemGraphTools(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "UnrealEd", "BlueprintGraph", "KismetCompiler"
        });
    }
}
