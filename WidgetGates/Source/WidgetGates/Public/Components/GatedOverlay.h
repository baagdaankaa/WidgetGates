// Copyright Bohdan Sofronii. All Rights Reserved.

#pragma once

#include "Components/Overlay.h"
#include "Components/SlateWrapperTypes.h"
#include "Layout/Margin.h"
#include "Templates/SharedPointer.h"
#include "Types/SlateEnums.h"
#include "WidgetGateTypes.h"
#include "GatedOverlay.generated.h"

class UPanelSlot;
class UUserWidget;
class UWidgetGate;
class UWidgetGateSet;

struct FPropertyChangedEvent;
struct FStreamableHandle;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnGatedWidgetAdded, UUserWidget*, Widget, UPanelSlot*, PanelSlot);

/** Runtime copy of one FWidgetGateGroup. */
USTRUCT()
struct FGatedGroupInstance
{
	GENERATED_BODY()

	/** Runtime copies of the group's gates, outered to the panel. */
	UPROPERTY()
	TArray<TObjectPtr<UWidgetGate>> Gates;

	EWidgetGateMode Mode = EWidgetGateMode::All;
	bool bInvert = false;
};

/** Runtime state of one FWidgetGateEntry inside a UGatedOverlay. Move-only. */
USTRUCT()
struct FGatedEntryInstance
{
	GENERATED_BODY()

	FGatedEntryInstance() = default;
	FGatedEntryInstance(const FGatedEntryInstance&) = delete;
	FGatedEntryInstance(FGatedEntryInstance&&) = default;
	FGatedEntryInstance& operator=(const FGatedEntryInstance&) = delete;
	FGatedEntryInstance& operator=(FGatedEntryInstance&&) = default;

	UPROPERTY()
	TArray<FGatedGroupInstance> Groups;

	UPROPERTY()
	TObjectPtr<UUserWidget> Widget;

	UPROPERTY()
	TObjectPtr<UClass> LoadedClass;

	TSoftClassPtr<UUserWidget> WidgetClass;
	TSharedPtr<FStreamableHandle> LoadHandle;
	FMargin Padding;
	TEnumAsByte<EHorizontalAlignment> HAlign = HAlign_Fill;
	TEnumAsByte<EVerticalAlignment> VAlign = VAlign_Fill;
	EWidgetGateMode Mode = EWidgetGateMode::All;
	EWidgetGateUnmetPolicy UnmetPolicy = EWidgetGateUnmetPolicy::Destroy;
	ESlateVisibility RestoreVisibility = ESlateVisibility::SelfHitTestInvisible;

	/** Position of the entry across all gate sets of the panel. */
	int32 Order = INDEX_NONE;

	bool bPreload = false;
	bool bIsCollapsed = false;
	bool bIsEvaluating = false;
	bool bNeedsEvaluation = false;
};

template <>
struct TStructOpsTypeTraits<FGatedEntryInstance> : public TStructOpsTypeTraitsBase2<FGatedEntryInstance>
{
	enum
	{
		WithCopy = false
	};
};

/**
 * Overlay that adds widgets from UWidgetGateSet assets while their gates are Open.
 *
 * Drop it into any Widget Blueprint and assign GateSets. When the panel's Slate widget is built at runtime it copies
 * every gate, activates the copies and creates the widgets whose entries are Open, after any children added in the
 * Designer and in the order of the sets and their entries. Everything is torn down again when the panel releases
 * its Slate resources. In the Designer, entries with bPreviewInEditor are shown without evaluating any gate.
 */
UCLASS(meta = (DisplayName = "Gated Overlay"))
class WIDGETGATES_API UGatedOverlay : public UOverlay
{
	GENERATED_BODY()

public:
	/** Gated widgets currently created by this panel, including collapsed ones, in configured order. */
	UFUNCTION(BlueprintCallable, Category = "Widget Gates")
	TArray<UUserWidget*> GetGatedWidgets() const;

	virtual void ReleaseSlateResources(const bool bReleaseChildren) override;
	virtual void SynchronizeProperties() override;
	virtual void BeginDestroy() override;

	/** Gate sets whose entries this panel shows, in order. Entries of earlier sets come first. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Widget Gates")
	TArray<TObjectPtr<UWidgetGateSet>> GateSets;

	/** Broadcast after a gated widget was created and added to this panel. */
	UPROPERTY(BlueprintAssignable, Category = "Widget Gates")
	FOnGatedWidgetAdded OnGatedWidgetAdded;

protected:
	virtual void OnWidgetRebuilt() override;

	/** Called after a gated widget was created and added, before OnGatedWidgetAdded is broadcast. */
	virtual void NativeOnGatedWidgetAdded(UUserWidget* Widget, UPanelSlot* PanelSlot);

private:
	void Activate();
	void Deactivate(const bool bAllowUserCode);
	void RemoveStaleGatedWidgets();
	void BuildInstances();
	bool IsActivationCurrent(const uint32 Serial) const;

	void HandleGateStateChanged(const int32 EntryIndex);
	void HandleClassLoaded(const int32 EntryIndex, const uint32 Serial);

	EWidgetGateState ComputeEntryState(const int32 EntryIndex) const;
	void EvaluateEntry(const int32 EntryIndex);
	void ApplyEntryState(const int32 EntryIndex, const EWidgetGateState State);
	void RequestClassLoad(const int32 EntryIndex);
	void CreateGatedWidget(const int32 EntryIndex, UClass* WidgetClass);
	int32 FindInsertIndex(const int32 Order, const UWidget* ExcludedWidget) const;
	void MoveChildTo(UWidget* Child, const int32 TargetIndex);

#if WITH_EDITOR
	void RebuildPreview();
	void ClearPreview();
	void SubscribeToPropertyChanges();
	void UnsubscribeFromPropertyChanges();
	void HandleObjectPropertyChanged(UObject* Object, FPropertyChangedEvent& Event);
#endif // WITH_EDITOR

	UPROPERTY(Transient)
	TArray<FGatedEntryInstance> Instances;

	/** Gated widgets still parented here after a teardown that couldn't run user code; removed on the next chance. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UUserWidget>> StaleGatedWidgets;

#if WITH_EDITORONLY_DATA
	/** Designer-only preview children; never saved. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UUserWidget>> PreviewWidgets;
#endif // WITH_EDITORONLY_DATA

#if WITH_EDITOR
	FDelegateHandle ObjectPropertyChangedHandle;
#endif // WITH_EDITOR

	/** Children the panel had when it activated, i.e. the ones added in the Designer. Gated widgets go after them. */
	int32 DesignerChildCount = 0;

	/** Increments on every activation and deactivation, so stale callbacks can be recognized. */
	uint32 ActivationSerial = 0;

	bool bIsActive = false;
	bool bIsActivating = false;
};
