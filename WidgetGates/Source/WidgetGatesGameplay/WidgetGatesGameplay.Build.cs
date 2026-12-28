// Copyright Bohdan Sofronii. All Rights Reserved.

using UnrealBuildTool;

public class WidgetGatesGameplay : ModuleRules
{
	public WidgetGatesGameplay(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"WidgetGates",
			"GameplayTags",
			"AIModule",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"GameplayAbilities",
		});
	}
}
