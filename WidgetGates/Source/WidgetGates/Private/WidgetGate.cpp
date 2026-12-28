// Copyright Bohdan Sofronii. All Rights Reserved.

#include "WidgetGate.h"

#include "Blueprint/UserWidget.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "WidgetGatesLog.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(WidgetGate)

void UWidgetGate::SetOpen(const bool bOpen)
{
	if (!bIsActive)
	{
		UE_LOG(LogWidgetGates, Verbose, TEXT("%s: SetOpen(%s) ignored, the gate isn't active."), *GetPathName(),
			bOpen ? TEXT("true") : TEXT("false"));
		return;
	}

	SetRawState(bOpen ? EWidgetGateState::Open : EWidgetGateState::Closed);
}

void UWidgetGate::Refresh()
{
	if (bIsActive)
	{
		NativeOnRefresh();
	}
}

UUserWidget* UWidgetGate::GetOwningWidget() const
{
	return OwnerWidget.Get();
}

APlayerController* UWidgetGate::GetOwningPlayer() const
{
	const UUserWidget* Owner = OwnerWidget.Get();
	return Owner ? Owner->GetOwningPlayer() : nullptr;
}

APawn* UWidgetGate::GetOwningPawn() const
{
	const APlayerController* PlayerController = GetOwningPlayer();
	return PlayerController ? PlayerController->GetPawn() : nullptr;
}

APlayerState* UWidgetGate::GetOwningPlayerState() const
{
	const APlayerController* PlayerController = GetOwningPlayer();
	return PlayerController ? PlayerController->GetPlayerState<APlayerState>() : nullptr;
}

UWorld* UWidgetGate::GetWorld() const
{
	// Not calling Super keeps the CDO reporting a world implementation, so Blueprint gates get world-context nodes
	// (timers, GetPlayerController, ...).
	if (HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		return nullptr;
	}

	const UUserWidget* Owner = OwnerWidget.Get();
	return Owner ? Owner->GetWorld() : nullptr;
}

void UWidgetGate::Activate(UUserWidget* InOwnerWidget)
{
	if (bIsActive)
	{
		UE_LOG(LogWidgetGates, Warning, TEXT("%s: Activate called on an already active gate."), *GetPathName());
		return;
	}

	bIsActive = true;
	OwnerWidget = InOwnerWidget;
	RawState = EWidgetGateState::Unknown;

	// OnPossessedPawnChanged is broadcast on the authority from Possess/UnPossess and on clients from OnRep_Pawn,
	// so it covers the owning client as well.
	if (APlayerController* PlayerController = GetOwningPlayer())
	{
		PlayerController->OnPossessedPawnChanged.AddUniqueDynamic(this, &UWidgetGate::HandlePossessedPawnChanged);
		BoundController = PlayerController;
	}
	else
	{
		UE_LOG(LogWidgetGates, Verbose, TEXT("%s: no owning player, pawn changes won't be reported."), *GetPathName());
	}

	NativeOnActivated();
}

void UWidgetGate::Deactivate()
{
	if (!bIsActive)
	{
		return;
	}

	if (APlayerController* PlayerController = BoundController.Get())
	{
		PlayerController->OnPossessedPawnChanged.RemoveDynamic(this, &UWidgetGate::HandlePossessedPawnChanged);
	}
	BoundController.Reset();

	bIsActive = false;
	NativeOnDeactivated();

	OwnerWidget.Reset();
	RawState = EWidgetGateState::Unknown;
	StateChangedDelegate.Unbind();
}

bool UWidgetGate::IsActive() const
{
	return bIsActive;
}

EWidgetGateState UWidgetGate::GetState() const
{
	return bInvert ? UE::WidgetGates::Invert(RawState) : RawState;
}

FSimpleDelegate& UWidgetGate::OnStateChanged()
{
	return StateChangedDelegate;
}

void UWidgetGate::NativeOnActivated()
{
	OnActivated();
}

void UWidgetGate::NativeOnDeactivated()
{
	OnDeactivated();
}

void UWidgetGate::NativeOnContextChanged(APawn* OldPawn, APawn* NewPawn)
{
	OnContextChanged(OldPawn, NewPawn);
}

void UWidgetGate::NativeOnRefresh()
{
	OnRefresh();
}

void UWidgetGate::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	if (!bIsActive)
	{
		return;
	}

	NativeOnContextChanged(OldPawn, NewPawn);
	Refresh();
}

void UWidgetGate::SetRawState(const EWidgetGateState NewState)
{
	const EWidgetGateState OldState = GetState();
	RawState = NewState;
	if (GetState() != OldState)
	{
		StateChangedDelegate.ExecuteIfBound();
	}
}
