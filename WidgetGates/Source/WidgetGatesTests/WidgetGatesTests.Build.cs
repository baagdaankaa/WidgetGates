// Copyright Bohdan Sofronii. All Rights Reserved.

using UnrealBuildTool;

public class WidgetGatesTests : ModuleRules
{
	public WidgetGatesTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"WidgetGates",
		});
	}
}
