// Copyright Bohdan Sofronii. All Rights Reserved.

#pragma once

#include "Containers/ArrayView.h"
#include "Layout/Margin.h"
#include "Types/SlateEnums.h"
#include "UObject/ObjectPtr.h"
#include "UObject/SoftObjectPtr.h"
#include "WidgetGateTypes.generated.h"

class UUserWidget;
class UWidgetGate;

/** Three-valued result of a gate, a group or an entry. Only Open shows a widget. */
UENUM(BlueprintType)
enum class EWidgetGateState : uint8
{
	/** Not decided yet, for example before a gate has evaluated. Treated as "not present". */
	Unknown,
	/** The condition isn't met; the widget isn't shown. */
	Closed,
	/** The condition is met; the widget is shown. */
	Open
};

/** How several states are combined into one. */
UENUM(BlueprintType)
enum class EWidgetGateMode : uint8
{
	/** Open only when every input is Open. Closed as soon as one input is Closed. */
	All,
	/** Open as soon as one input is Open. Closed only when every input is Closed. */
	Any
};

/** What happens to an existing widget when its entry stops being Open. */
UENUM(BlueprintType)
enum class EWidgetGateUnmetPolicy : uint8
{
	/** Remove the widget from the panel and release it. It is created again when the entry opens. */
	Destroy,
	/** Keep the widget and collapse it. Its previous visibility is restored when the entry opens. */
	Collapse
};

/** A set of gates combined with one mode, optionally inverted as a whole. */
USTRUCT(BlueprintType)
struct WIDGETGATES_API FWidgetGateGroup
{
	GENERATED_BODY()

	/** How the states of the gates in this group are combined. An empty group is Open. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Widget Gates")
	EWidgetGateMode Mode = EWidgetGateMode::All;

	/** Inverts the combined state of the group (Open and Closed swap, Unknown stays Unknown). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Widget Gates")
	bool bInvert = false;

	/** Gate templates. Panels never activate these; they work on their own copies. Null entries are skipped. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Instanced, Category = "Widget Gates")
	TArray<TObjectPtr<UWidgetGate>> Gates;
};

/** One widget a gated panel may show, together with its layout and the conditions that show it. */
USTRUCT(BlueprintType)
struct WIDGETGATES_API FWidgetGateEntry
{
	GENERATED_BODY()

	/** Widget class created when the entry is Open. Loaded asynchronously the first time it's needed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Widget")
	TSoftClassPtr<UUserWidget> WidgetClass;

	/** Starts loading the widget class as soon as the panel activates, instead of when the entry first opens. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Widget")
	bool bPreload = false;

	/** What happens to an existing widget when the entry stops being Open. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Widget", meta = (DisplayName = "When Unmet"))
	EWidgetGateUnmetPolicy UnmetPolicy = EWidgetGateUnmetPolicy::Destroy;

	/** Horizontal alignment of the widget's slot in the panel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout")
	TEnumAsByte<EHorizontalAlignment> HAlign = HAlign_Fill;

	/** Vertical alignment of the widget's slot in the panel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout")
	TEnumAsByte<EVerticalAlignment> VAlign = VAlign_Fill;

	/** Padding of the widget's slot in the panel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Layout")
	FMargin Padding;

	/** Shows the widget in the UMG Designer regardless of its gates. Editor only; has no effect at runtime. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Editor")
	bool bPreviewInEditor = false;

	/** How the states of the groups are combined. No groups means the widget is always shown. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Conditions")
	EWidgetGateMode Mode = EWidgetGateMode::All;

	/** Condition groups of this entry. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Conditions")
	TArray<FWidgetGateGroup> Groups;
};

namespace UE::WidgetGates
{
	/**
	 * Combines states with three-valued (Kleene) logic.
	 * All: any Closed gives Closed, otherwise any Unknown gives Unknown, otherwise Open.
	 * Any: any Open gives Open, otherwise any Unknown gives Unknown, otherwise Closed.
	 * Empty input gives Open in both modes ("no conditions" means always shown).
	 */
	WIDGETGATES_API EWidgetGateState Combine(const EWidgetGateMode Mode, const TConstArrayView<EWidgetGateState> States);

	/** Swaps Open and Closed. Unknown stays Unknown. */
	WIDGETGATES_API EWidgetGateState Invert(const EWidgetGateState State);
} // namespace UE::WidgetGates
