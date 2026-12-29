using UnrealBuildTool;

public class PadCrafterBridge : ModuleRules
{
	public PadCrafterBridge(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "ApplicationCore", "Engine", "InputCore", "EnhancedInput", "UnrealEd",
			"Slate", "SlateCore", "ToolMenus", "AssetRegistry", "DeveloperSettings", "Projects"
		});
	}
}
