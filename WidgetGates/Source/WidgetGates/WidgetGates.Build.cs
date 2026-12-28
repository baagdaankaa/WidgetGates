// Copyright Bohdan Sofronii. All Rights Reserved.

using UnrealBuildTool;

public class WidgetGates : ModuleRules
{
	public WidgetGates(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// SlateCore is public because FMargin and the Slate alignment enums appear in WidgetGateTypes.h.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"SlateCore",
			"UMG",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate",
		});
	}
}
