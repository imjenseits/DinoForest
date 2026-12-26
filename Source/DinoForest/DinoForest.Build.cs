using UnrealBuildTool;

public class DinoForest : ModuleRules
{
	public DinoForest(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "Slate", "SlateCore", "AnimationCore", "RHI", "RenderCore"
		});
		PublicIncludePaths.Add("DinoForest");
	}
}
