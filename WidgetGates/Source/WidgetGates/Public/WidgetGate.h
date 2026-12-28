// Copyright Bohdan Sofronii. All Rights Reserved.

#pragma once

#include "Delegates/Delegate.h"
#include "UObject/Object.h"
#include "UObject/WeakObjectPtr.h"
#include "WidgetGateTypes.h"
#include "WidgetGate.generated.h"

class APawn;
class APlayerController;
class APlayerState;
class UUserWidget;
class UWorld;

/**
 * One condition that decides whether a gated widget is shown.
 *
 * Gates are configured inline in a UWidgetGateSet. Those objects are templates: a UGatedOverlay duplicates each one
 * and only ever calls Activate() / Deactivate() on its own runtime copy, so a gate can keep per-widget state.
 *
 * Subclass in C++ or Blueprint:
 * - C++: override NativeOnActivated, NativeOnContextChanged, NativeOnRefresh and NativeOnDeactivated. The base
 *   versions fire the matching Blueprint event, so always call Super: last in the setup hooks, first in
 *   NativeOnDeactivated. That way Blueprint code always runs against fully set up native state.
 * - Blueprint: implement OnActivated, OnContextChanged, OnRefresh and OnDeactivated.
 * - Evaluate in OnActivated and OnRefresh and report the result with SetOpen(). Release whatever you bound in
 *   OnDeactivated.
 * - A pawn change of the owning player fires OnContextChanged and is always followed by OnRefresh.
 * - A gate that never calls SetOpen() stays Unknown, so the widget it guards never appears.
 * - bInvert is applied on top of the reported state; GetState() already includes it.
 */
UCLASS(Abstract, Blueprintable, EditInlineNew, DefaultToInstanced, CollapseCategories)
class WIDGETGATES_API UWidgetGate : public UObject
{
	GENERATED_BODY()

public:
	/** Reports the gate's result. Ignored while the gate isn't active (for example on templates). */
	UFUNCTION(BlueprintCallable, Category = "Widget Gate")
	void SetOpen(const bool bOpen);

	/** Asks the gate to re-evaluate by calling OnRefresh. Call it when something the gate depends on changed. */
	UFUNCTION(BlueprintCallable, Category = "Widget Gate")
	void Refresh();

	/** User widget that owns the panel this gate belongs to. Null while inactive. */
	UFUNCTION(BlueprintPure, Category = "Widget Gate")
	UUserWidget* GetOwningWidget() const;

	/** Player controller of the owning widget. Null while inactive or when the widget has no owning player. */
	UFUNCTION(BlueprintPure, Category = "Widget Gate")
	APlayerController* GetOwningPlayer() const;

	/** Pawn currently possessed by the owning player, if any. */
	UFUNCTION(BlueprintPure, Category = "Widget Gate")
	APawn* GetOwningPawn() const;

	/** Player state of the owning player, if any. */
	UFUNCTION(BlueprintPure, Category = "Widget Gate")
	APlayerState* GetOwningPlayerState() const;

	/** Returns the owning widget's world, or null for templates and the class default object. */
	virtual UWorld* GetWorld() const override;

	/**
	 * Starts the gate for a panel. Called by the panel on its runtime copy only. Subscribes to pawn changes of the
	 * owning player and then calls OnActivated.
	 */
	void Activate(UUserWidget* InOwnerWidget);

	/** Stops the gate: unsubscribes, calls OnDeactivated, resets the state to Unknown and unbinds OnStateChanged. */
	void Deactivate();

	/** Whether the gate is between Activate() and Deactivate(). */
	bool IsActive() const;

	/** Current state with bInvert applied. */
	EWidgetGateState GetState() const;

	/** Fires whenever GetState() changes. Bound by the panel that activated the gate. */
	FSimpleDelegate& OnStateChanged();

protected:
	/** Called after the gate is activated. Evaluate and call SetOpen here, and bind to whatever the gate watches. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Widget Gate")
	void OnActivated();

	/**
	 * Called when the gate is deactivated. Release everything bound in OnActivated. SetOpen is ignored here.
	 * Not called when the owning panel is garbage-collected without being torn down normally, so only hold weak
	 * bindings (AddUObject, AddDynamic, UObject timers) that become harmless once the gate is gone.
	 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Widget Gate")
	void OnDeactivated();

	/**
	 * Called when the owning player's pawn changes (either pawn can be null). Rebind to the new pawn here;
	 * OnRefresh follows automatically.
	 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Widget Gate")
	void OnContextChanged(APawn* OldPawn, APawn* NewPawn);

	/** Called by Refresh while the gate is active. Re-evaluate and call SetOpen here. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Widget Gate")
	void OnRefresh();

	virtual void NativeOnActivated();
	virtual void NativeOnDeactivated();
	virtual void NativeOnContextChanged(APawn* OldPawn, APawn* NewPawn);
	virtual void NativeOnRefresh();

	/** Inverts the gate's result (Open and Closed swap, Unknown stays Unknown). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Widget Gate")
	bool bInvert = false;

private:
	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	void SetRawState(const EWidgetGateState NewState);

	TWeakObjectPtr<UUserWidget> OwnerWidget;
	TWeakObjectPtr<APlayerController> BoundController;
	FSimpleDelegate StateChangedDelegate;
	EWidgetGateState RawState = EWidgetGateState::Unknown;
	bool bIsActive = false;
};
