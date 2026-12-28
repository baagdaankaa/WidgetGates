// Copyright Bohdan Sofronii. All Rights Reserved.

#include "Components/GatedOverlay.h"

#include "Blueprint/UserWidget.h"
#include "Components/OverlaySlot.h"
#include "Components/PanelSlot.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "GameFramework/PlayerController.h"
#include "Misc/ScopeExit.h"
#include "UObject/GCObjectScopeGuard.h"
#include "UObject/UObjectGlobals.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "WidgetGate.h"
#include "WidgetGateSet.h"
#include "WidgetGatesLog.h"

#if WITH_EDITOR
	#include "UObject/UnrealType.h"
#endif // WITH_EDITOR

#include UE_INLINE_GENERATED_CPP_BY_NAME(GatedOverlay)

namespace GatedOverlay::Private
{
	static void ApplySlotLayout(UPanelSlot* PanelSlot, const TEnumAsByte<EHorizontalAlignment> HAlign,
		const TEnumAsByte<EVerticalAlignment> VAlign, const FMargin& Padding)
	{
		if (UOverlaySlot* OverlaySlot = Cast<UOverlaySlot>(PanelSlot))
		{
			OverlaySlot->SetHorizontalAlignment(HAlign);
			OverlaySlot->SetVerticalAlignment(VAlign);
			OverlaySlot->SetPadding(Padding);
		}
	}

#if WITH_EDITOR
	/** Owner classes whose overlay is building its Designer preview right now; stops cycles such as A -> B -> A. */
	TSet<const UClass*> ClassesBuildingPreview;
#endif // WITH_EDITOR
} // namespace GatedOverlay::Private

TArray<UUserWidget*> UGatedOverlay::GetGatedWidgets() const
{
	TArray<UUserWidget*> Widgets;
	for (const FGatedEntryInstance& Instance : Instances)
	{
		if (Instance.Widget)
		{
			Widgets.Add(Instance.Widget);
		}
	}
	return Widgets;
}

void UGatedOverlay::ReleaseSlateResources(const bool bReleaseChildren)
{
	const bool bAllowUserCode = CanSafelyRouteCall() && !IsGarbageCollecting();
	Deactivate(bAllowUserCode);
	if (bAllowUserCode)
	{
		RemoveStaleGatedWidgets();
	}

#if WITH_EDITOR
	UnsubscribeFromPropertyChanges();
	// Without user code the preview children stay tracked, so the next ClearPreview still removes them.
	if (bAllowUserCode)
	{
		ClearPreview();
	}
#endif // WITH_EDITOR

	Super::ReleaseSlateResources(bReleaseChildren);
}

void UGatedOverlay::SynchronizeProperties()
{
	Super::SynchronizeProperties();

#if WITH_EDITOR
	if (IsDesignTime())
	{
		SubscribeToPropertyChanges();
		RebuildPreview();
	}
#endif // WITH_EDITOR
}

void UGatedOverlay::BeginDestroy()
{
	// Running gate or widget code during destruction isn't safe; the gates only hold weak bindings, so dropping
	// them is enough.
	Deactivate(false);

#if WITH_EDITOR
	UnsubscribeFromPropertyChanges();
#endif // WITH_EDITOR

	Super::BeginDestroy();
}

void UGatedOverlay::OnWidgetRebuilt()
{
	Super::OnWidgetRebuilt();

	if (!IsDesignTime())
	{
		Activate();
	}
}

void UGatedOverlay::NativeOnGatedWidgetAdded(UUserWidget* Widget, UPanelSlot* PanelSlot)
{
}

void UGatedOverlay::Activate()
{
	if (bIsActive)
	{
		return;
	}

	// Gated widgets left behind by a teardown that couldn't run user code must not count as Designer children.
	RemoveStaleGatedWidgets();
	if (bIsActive)
	{
		return;
	}

	bIsActive = true;
	bIsActivating = true;
	const uint32 Serial = ++ActivationSerial;
	DesignerChildCount = GetChildrenCount();

	BuildInstances();

	UUserWidget* OwningUserWidget = GetTypedOuter<UUserWidget>();
	if (OwningUserWidget == nullptr)
	{
		UE_LOG(
			LogWidgetGates, Warning, TEXT("%s: no owning user widget, gates have no player context."), *GetPathName());
	}

	// Gate activation runs user code that may tear down (or even rebuild) the panel, so every access re-checks the
	// activation and goes through indices instead of references.
	for (int32 EntryIndex = 0; IsActivationCurrent(Serial) && EntryIndex < Instances.Num(); ++EntryIndex)
	{
		for (int32 GroupIndex = 0; IsActivationCurrent(Serial) && GroupIndex < Instances[EntryIndex].Groups.Num();
			++GroupIndex)
		{
			for (int32 GateIndex = 0;
				IsActivationCurrent(Serial) && GateIndex < Instances[EntryIndex].Groups[GroupIndex].Gates.Num();
				++GateIndex)
			{
				UWidgetGate* Gate = Instances[EntryIndex].Groups[GroupIndex].Gates[GateIndex];
				Gate->OnStateChanged().BindUObject(this, &UGatedOverlay::HandleGateStateChanged, EntryIndex);
				Gate->Activate(OwningUserWidget);
			}
		}
	}
	if (!IsActivationCurrent(Serial))
	{
		return;
	}

	bIsActivating = false;

	for (int32 EntryIndex = 0; IsActivationCurrent(Serial) && EntryIndex < Instances.Num(); ++EntryIndex)
	{
		if (Instances[EntryIndex].bPreload)
		{
			RequestClassLoad(EntryIndex);
		}
	}

	for (int32 EntryIndex = 0; IsActivationCurrent(Serial) && EntryIndex < Instances.Num(); ++EntryIndex)
	{
		EvaluateEntry(EntryIndex);
	}
}

void UGatedOverlay::Deactivate(const bool bAllowUserCode)
{
	if (!bIsActive)
	{
		return;
	}

	bIsActive = false;
	bIsActivating = false;
	++ActivationSerial;

	// Take the instances out first, so any re-entrant call from user code below sees an empty, inactive panel.
	TArray<FGatedEntryInstance> OldInstances = MoveTemp(Instances);
	Instances.Reset();

	TArray<UObject*> ObjectsToKeepAlive;
	TArray<UWidgetGate*> Gates;
	TArray<UUserWidget*> Widgets;
	for (FGatedEntryInstance& Instance : OldInstances)
	{
		for (const FGatedGroupInstance& Group : Instance.Groups)
		{
			for (UWidgetGate* Gate : Group.Gates)
			{
				if (Gate)
				{
					Gate->OnStateChanged().Unbind();
					Gates.Add(Gate);
					ObjectsToKeepAlive.Add(Gate);
				}
			}
		}

		if (Instance.LoadHandle.IsValid())
		{
			Instance.LoadHandle->CancelHandle();
			Instance.LoadHandle.Reset();
		}

		if (Instance.Widget)
		{
			Widgets.Add(Instance.Widget);
			ObjectsToKeepAlive.Add(Instance.Widget);
		}
	}

	if (!bAllowUserCode)
	{
		// Removing a child runs its destruction code, so it's left for the next activation or release.
		for (UUserWidget* Widget : Widgets)
		{
			if (Widget->GetParent() == this)
			{
				StaleGatedWidgets.Add(Widget);
			}
		}
		return;
	}

	// The instances no longer reference these objects, keep them alive while user code runs.
	const TGCObjectsScopeGuard<UObject> KeepAlive(ObjectsToKeepAlive);

	for (UWidgetGate* Gate : Gates)
	{
		Gate->Deactivate();
	}

	for (UUserWidget* Widget : Widgets)
	{
		if (Widget->GetParent() == this)
		{
			Widget->RemoveFromParent();
		}
	}
}

void UGatedOverlay::RemoveStaleGatedWidgets()
{
	const TArray<TObjectPtr<UUserWidget>> StaleWidgets = MoveTemp(StaleGatedWidgets);
	StaleGatedWidgets.Reset();

	for (UUserWidget* StaleWidget : StaleWidgets)
	{
		if (StaleWidget && StaleWidget->GetParent() == this)
		{
			StaleWidget->RemoveFromParent();
		}
	}
}

void UGatedOverlay::BuildInstances()
{
	Instances.Reset();

	int32 Order = 0;
	for (const UWidgetGateSet* GateSet : GateSets)
	{
		if (GateSet == nullptr)
		{
			continue;
		}

		for (int32 EntryIndex = 0; EntryIndex < GateSet->Entries.Num(); ++EntryIndex)
		{
			const FWidgetGateEntry& Entry = GateSet->Entries[EntryIndex];
			if (Entry.WidgetClass.IsNull())
			{
				UE_LOG(LogWidgetGates, Warning, TEXT("%s: entry %d of %s has no widget class, skipped."),
					*GetPathName(), EntryIndex, *GateSet->GetPathName());
				continue;
			}

			FGatedEntryInstance& Instance = Instances.AddDefaulted_GetRef();
			Instance.Order = Order++;
			Instance.WidgetClass = Entry.WidgetClass;
			Instance.bPreload = Entry.bPreload;
			Instance.UnmetPolicy = Entry.UnmetPolicy;
			Instance.HAlign = Entry.HAlign;
			Instance.VAlign = Entry.VAlign;
			Instance.Padding = Entry.Padding;
			Instance.Mode = Entry.Mode;

			for (const FWidgetGateGroup& Group : Entry.Groups)
			{
				FGatedGroupInstance& GroupInstance = Instance.Groups.AddDefaulted_GetRef();
				GroupInstance.Mode = Group.Mode;
				GroupInstance.bInvert = Group.bInvert;

				for (const UWidgetGate* TemplateGate : Group.Gates)
				{
					if (TemplateGate == nullptr)
					{
						continue;
					}

					// The template lives in the asset and must never be activated or modified.
					UWidgetGate* Gate = DuplicateObject<UWidgetGate>(TemplateGate, this);
					Gate->SetFlags(RF_Transient);
					GroupInstance.Gates.Add(Gate);
				}
			}
		}
	}
}

bool UGatedOverlay::IsActivationCurrent(const uint32 Serial) const
{
	return bIsActive && ActivationSerial == Serial;
}

void UGatedOverlay::HandleGateStateChanged(const int32 EntryIndex)
{
	// Every entry is evaluated once activation finishes.
	if (!bIsActivating)
	{
		EvaluateEntry(EntryIndex);
	}
}

void UGatedOverlay::HandleClassLoaded(const int32 EntryIndex, const uint32 Serial)
{
	if (!IsActivationCurrent(Serial) || !Instances.IsValidIndex(EntryIndex))
	{
		return;
	}

	FGatedEntryInstance& Instance = Instances[EntryIndex];
	Instance.LoadedClass = Instance.WidgetClass.Get();
	if (Instance.LoadedClass == nullptr)
	{
		UE_LOG(LogWidgetGates, Warning, TEXT("%s: failed to load widget class %s."), *GetPathName(),
			*Instance.WidgetClass.ToString());
		return;
	}

	EvaluateEntry(EntryIndex);
}

EWidgetGateState UGatedOverlay::ComputeEntryState(const int32 EntryIndex) const
{
	const FGatedEntryInstance& Instance = Instances[EntryIndex];

	TArray<EWidgetGateState, TInlineAllocator<8>> GroupStates;
	for (const FGatedGroupInstance& Group : Instance.Groups)
	{
		TArray<EWidgetGateState, TInlineAllocator<8>> GateStates;
		for (const UWidgetGate* Gate : Group.Gates)
		{
			if (Gate)
			{
				GateStates.Add(Gate->GetState());
			}
		}

		const EWidgetGateState GroupState = UE::WidgetGates::Combine(Group.Mode, GateStates);
		GroupStates.Add(Group.bInvert ? UE::WidgetGates::Invert(GroupState) : GroupState);
	}

	return UE::WidgetGates::Combine(Instance.Mode, GroupStates);
}

void UGatedOverlay::EvaluateEntry(const int32 EntryIndex)
{
	if (!bIsActive || bIsActivating || !Instances.IsValidIndex(EntryIndex))
	{
		return;
	}

	// Applying a state runs user code that can toggle gates of the same entry; flag it and loop instead of recursing.
	if (Instances[EntryIndex].bIsEvaluating)
	{
		Instances[EntryIndex].bNeedsEvaluation = true;
		return;
	}

	const uint32 Serial = ActivationSerial;
	Instances[EntryIndex].bIsEvaluating = true;
	do
	{
		Instances[EntryIndex].bNeedsEvaluation = false;
		ApplyEntryState(EntryIndex, ComputeEntryState(EntryIndex));
		if (!IsActivationCurrent(Serial) || !Instances.IsValidIndex(EntryIndex))
		{
			return;
		}
	}
	while (Instances[EntryIndex].bNeedsEvaluation);
	Instances[EntryIndex].bIsEvaluating = false;
}

void UGatedOverlay::ApplyEntryState(const int32 EntryIndex, const EWidgetGateState State)
{
	FGatedEntryInstance& Instance = Instances[EntryIndex];

	if (State == EWidgetGateState::Open)
	{
		if (UUserWidget* Widget = Instance.Widget)
		{
			if (Instance.bIsCollapsed)
			{
				Instance.bIsCollapsed = false;
				Widget->SetVisibility(Instance.RestoreVisibility);
			}
			return;
		}

		if (Instance.LoadedClass == nullptr)
		{
			Instance.LoadedClass = Instance.WidgetClass.Get();
		}
		if (Instance.LoadedClass == nullptr)
		{
			// Evaluated again when the load finishes.
			RequestClassLoad(EntryIndex);
			return;
		}

		CreateGatedWidget(EntryIndex, Instance.LoadedClass);
		return;
	}

	UUserWidget* Widget = Instance.Widget;
	if (Widget == nullptr)
	{
		return;
	}

	if (Instance.UnmetPolicy == EWidgetGateUnmetPolicy::Collapse)
	{
		if (!Instance.bIsCollapsed)
		{
			Instance.bIsCollapsed = true;
			Instance.RestoreVisibility = Widget->GetVisibility();
			Widget->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}

	Instance.Widget = nullptr;
	Instance.bIsCollapsed = false;
	if (Widget->GetParent() == this)
	{
		Widget->RemoveFromParent();
	}
}

void UGatedOverlay::RequestClassLoad(const int32 EntryIndex)
{
	FGatedEntryInstance& Instance = Instances[EntryIndex];
	if (Instance.LoadedClass || Instance.LoadHandle.IsValid())
	{
		return;
	}

	if (UClass* AlreadyLoaded = Instance.WidgetClass.Get())
	{
		Instance.LoadedClass = AlreadyLoaded;
		return;
	}

	if (!UAssetManager::IsInitialized())
	{
		UE_LOG(LogWidgetGates, Error, TEXT("%s: asset manager not initialized, can't load %s."), *GetPathName(),
			*Instance.WidgetClass.ToString());
		return;
	}

	const uint32 Serial = ActivationSerial;
	const FSoftObjectPath ClassPath = Instance.WidgetClass.ToSoftObjectPath();
	TSharedPtr<FStreamableHandle> Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		ClassPath, FStreamableDelegate::CreateUObject(this, &UGatedOverlay::HandleClassLoaded, EntryIndex, Serial));

	// The completion callback may already have run and torn the panel down.
	if (!IsActivationCurrent(Serial) || !Instances.IsValidIndex(EntryIndex))
	{
		if (Handle.IsValid())
		{
			Handle->CancelHandle();
		}
		return;
	}

	Instances[EntryIndex].LoadHandle = MoveTemp(Handle);
}

void UGatedOverlay::CreateGatedWidget(const int32 EntryIndex, UClass* WidgetClass)
{
	const uint32 Serial = ActivationSerial;

	UUserWidget* NewWidget = nullptr;
	if (UUserWidget* OwningUserWidget = GetTypedOuter<UUserWidget>())
	{
		NewWidget = CreateWidget<UUserWidget>(OwningUserWidget, WidgetClass);
	}
	else if (APlayerController* OwningPlayer = GetOwningPlayer())
	{
		NewWidget = CreateWidget<UUserWidget>(OwningPlayer, WidgetClass);
	}
	else
	{
		UE_LOG(LogWidgetGates, Warning, TEXT("%s: no owning user widget or player to create %s."), *GetPathName(),
			*GetNameSafe(WidgetClass));
		return;
	}

	if (NewWidget == nullptr)
	{
		UE_LOG(LogWidgetGates, Warning, TEXT("%s: failed to create %s."), *GetPathName(), *GetNameSafe(WidgetClass));
		return;
	}

	// CreateWidget runs the widget's initialization code.
	if (!IsActivationCurrent(Serial) || !Instances.IsValidIndex(EntryIndex))
	{
		return;
	}

	const int32 Order = Instances[EntryIndex].Order;
	Instances[EntryIndex].Widget = NewWidget;
	Instances[EntryIndex].bIsCollapsed = false;

	// Adding to a live panel builds the widget and runs its construction code.
	AddChild(NewWidget);
	if (!IsActivationCurrent(Serial) || !Instances.IsValidIndex(EntryIndex) || Instances[EntryIndex].Widget != NewWidget
		|| NewWidget->GetParent() != this)
	{
		return;
	}

	MoveChildTo(NewWidget, FindInsertIndex(Order, NewWidget));

	const FGatedEntryInstance& Instance = Instances[EntryIndex];
	GatedOverlay::Private::ApplySlotLayout(NewWidget->Slot, Instance.HAlign, Instance.VAlign, Instance.Padding);

	NativeOnGatedWidgetAdded(NewWidget, NewWidget->Slot);
	if (!IsActivationCurrent(Serial) || NewWidget->GetParent() != this)
	{
		return;
	}

	OnGatedWidgetAdded.Broadcast(NewWidget, NewWidget->Slot);
}

int32 UGatedOverlay::FindInsertIndex(const int32 Order, const UWidget* ExcludedWidget) const
{
	const int32 LastIndex = GetChildrenCount() - 1;

	// Before the first gated widget that comes later in configured order, otherwise at the end.
	int32 TargetIndex = LastIndex;
	for (const FGatedEntryInstance& Instance : Instances)
	{
		if (Instance.Order > Order && Instance.Widget && Instance.Widget != ExcludedWidget)
		{
			const int32 ChildIndex = GetChildIndex(Instance.Widget);
			if (ChildIndex != INDEX_NONE)
			{
				TargetIndex = FMath::Min(TargetIndex, ChildIndex);
			}
		}
	}

	// Never in front of the children added in the Designer.
	return FMath::Max(TargetIndex, FMath::Min(DesignerChildCount, LastIndex));
}

void UGatedOverlay::MoveChildTo(UWidget* Child, const int32 TargetIndex)
{
	const int32 CurrentIndex = GetChildIndex(Child);
	if (CurrentIndex == INDEX_NONE || CurrentIndex == TargetIndex)
	{
		return;
	}

	ShiftChild(TargetIndex, Child);

	if (!MyOverlay.IsValid())
	{
		// The next RebuildWidget builds the Slate slots in UMG order.
		return;
	}

	// ShiftChild only reorders the UMG slots; the live SOverlay keeps the order slots were added in. Re-add the Slate
	// slots from the first moved index so both agree. The SWidgets are held here so removing their slot doesn't
	// destroy them.
	const int32 FirstIndex = FMath::Min(CurrentIndex, TargetIndex);
	TArray<TSharedRef<SWidget>> SlateWidgets;
	for (int32 SlotIndex = FirstIndex; SlotIndex < Slots.Num(); ++SlotIndex)
	{
		UWidget* Content = Slots[SlotIndex] ? Slots[SlotIndex]->Content.Get() : nullptr;
		const TSharedRef<SWidget> SlateWidget = Content ? Content->TakeWidget() : SNullWidget::NullWidget;
		SlateWidgets.Add(SlateWidget);
		MyOverlay->RemoveSlot(SlateWidget);
	}

	for (int32 SlotIndex = FirstIndex; SlotIndex < Slots.Num(); ++SlotIndex)
	{
		if (UOverlaySlot* OverlaySlot = Cast<UOverlaySlot>(Slots[SlotIndex]))
		{
			OverlaySlot->BuildSlot(MyOverlay.ToSharedRef());
		}
	}
}

#if WITH_EDITOR
void UGatedOverlay::RebuildPreview()
{
	ClearPreview();

	UUserWidget* OwningUserWidget = GetTypedOuter<UUserWidget>();
	if (OwningUserWidget == nullptr)
	{
		return;
	}

	TSet<const UClass*>& ClassesBuildingPreview = GatedOverlay::Private::ClassesBuildingPreview;
	const UClass* OwnerClass = OwningUserWidget->GetClass();
	bool bIsOwnerAlreadyBuilding = false;
	ClassesBuildingPreview.Add(OwnerClass, &bIsOwnerAlreadyBuilding);
	if (bIsOwnerAlreadyBuilding)
	{
		UE_LOG(LogWidgetGates, Warning, TEXT("%s: preview of %s is already being built, skipped."), *GetPathName(),
			*GetNameSafe(OwnerClass));
		return;
	}
	ON_SCOPE_EXIT
	{
		ClassesBuildingPreview.Remove(OwnerClass);
	};

	for (const UWidgetGateSet* GateSet : GateSets)
	{
		if (GateSet == nullptr)
		{
			continue;
		}

		for (const FWidgetGateEntry& Entry : GateSet->Entries)
		{
			if (!Entry.bPreviewInEditor || Entry.WidgetClass.IsNull())
			{
				continue;
			}

			UClass* WidgetClass = Entry.WidgetClass.LoadSynchronous();
			if (WidgetClass == nullptr)
			{
				UE_LOG(LogWidgetGates, Warning, TEXT("%s: preview class %s failed to load."), *GetPathName(),
					*Entry.WidgetClass.ToString());
				continue;
			}

			// Covers self-reference and indirect cycles (A previews B, B's overlay previews A).
			if (ClassesBuildingPreview.Contains(WidgetClass))
			{
				UE_LOG(LogWidgetGates, Warning, TEXT("%s: previewing %s would recurse, skipped."), *GetPathName(),
					*GetNameSafe(WidgetClass));
				continue;
			}

			UUserWidget* PreviewWidget = CreateWidget<UUserWidget>(OwningUserWidget, WidgetClass);
			if (PreviewWidget == nullptr)
			{
				continue;
			}

			// Designing keeps NativeConstruct from running; transient keeps the preview out of any saved package.
			PreviewWidget->SetFlags(RF_Transient);
			PreviewWidget->SetDesignerFlags(GetDesignerFlags() | EWidgetDesignFlags::Designing);
			PreviewWidgets.Add(PreviewWidget);

			if (UPanelSlot* PanelSlot = AddChild(PreviewWidget))
			{
				PanelSlot->SetFlags(RF_Transient);
				GatedOverlay::Private::ApplySlotLayout(PanelSlot, Entry.HAlign, Entry.VAlign, Entry.Padding);
			}
		}
	}
}

void UGatedOverlay::ClearPreview()
{
	const TArray<TObjectPtr<UUserWidget>> OldPreviewWidgets = MoveTemp(PreviewWidgets);
	PreviewWidgets.Reset();

	for (UUserWidget* PreviewWidget : OldPreviewWidgets)
	{
		if (PreviewWidget && PreviewWidget->GetParent() == this)
		{
			RemoveChild(PreviewWidget);
		}
	}
}

void UGatedOverlay::SubscribeToPropertyChanges()
{
	if (!ObjectPropertyChangedHandle.IsValid())
	{
		ObjectPropertyChangedHandle = FCoreUObjectDelegates::OnObjectPropertyChanged.AddUObject(
			this, &UGatedOverlay::HandleObjectPropertyChanged);
	}
}

void UGatedOverlay::UnsubscribeFromPropertyChanges()
{
	if (ObjectPropertyChangedHandle.IsValid())
	{
		FCoreUObjectDelegates::OnObjectPropertyChanged.Remove(ObjectPropertyChangedHandle);
		ObjectPropertyChangedHandle.Reset();
	}
}

void UGatedOverlay::HandleObjectPropertyChanged(UObject* Object, FPropertyChangedEvent& Event)
{
	if (Object == nullptr || !IsDesignTime() || !MyOverlay.IsValid())
	{
		return;
	}

	for (const UWidgetGateSet* GateSet : GateSets)
	{
		if (GateSet && (Object == GateSet || Object->IsIn(GateSet)))
		{
			RebuildPreview();
			return;
		}
	}
}
#endif // WITH_EDITOR
