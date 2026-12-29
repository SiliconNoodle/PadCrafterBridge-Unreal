using UnrealBuildTool;

public class PadCrafterBridge : ModuleRules
{
	public PadCrafterBridge(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "UnrealEd",
			"Slate", "SlateCore", "ToolMenus", "AssetRegistry", "DeveloperSettings", "Projects"
		});
	}
}
