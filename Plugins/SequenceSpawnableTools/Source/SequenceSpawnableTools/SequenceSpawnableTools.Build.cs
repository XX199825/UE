using UnrealBuildTool;

public class SequenceSpawnableTools : ModuleRules
{
    public SequenceSpawnableTools(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange(new[]
        {
            "Core",
            "CoreUObject",
            "Engine"
        });

        PrivateDependencyModuleNames.AddRange(new[]
        {
            "EditorFramework",
            "LevelSequence",
            "LevelSequenceEditor",
            "MovieScene",
            "Slate",
            "SlateCore",
            "ToolMenus",
            "UnrealEd"
        });
    }
}
