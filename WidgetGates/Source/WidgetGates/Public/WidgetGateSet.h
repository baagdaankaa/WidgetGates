// Copyright Bohdan Sofronii. All Rights Reserved.

#pragma once

#include "Engine/DataAsset.h"
#include "WidgetGateTypes.h"
#include "WidgetGateSet.generated.h"

/**
 * A list of gated widgets for UGatedOverlay. Gates are edited inline here; the asset holds the templates and panels
 * work on their own copies, so the same set can be used by any number of panels.
 */
UCLASS(BlueprintType, Const)
class WIDGETGATES_API UWidgetGateSet : public UDataAsset
{
	GENERATED_BODY()

public:
	/** Widgets in the order they are placed in the panel, each with the conditions that show it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Widget Gates", meta = (TitleProperty = "WidgetClass"))
	TArray<FWidgetGateEntry> Entries;
};
