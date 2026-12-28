// Copyright Bohdan Sofronii. All Rights Reserved.

#include "Gates/WidgetGate_OwnerTags.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "WidgetGatesLog.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(WidgetGate_OwnerTags)

void UWidgetGate_OwnerTags::NativeOnActivated()
{
	UpdateBinding();
	Evaluate();

	Super::NativeOnActivated();
}

void UWidgetGate_OwnerTags::NativeOnDeactivated()
{
	Super::NativeOnDeactivated();

	Unbind();
}

void UWidgetGate_OwnerTags::NativeOnRefresh()
{
	UpdateBinding();
	Evaluate();

	Super::NativeOnRefresh();
}

UAbilitySystemComponent* UWidgetGate_OwnerTags::FindAbilitySystemComponent() const
{
	if (UAbilitySystemComponent* PawnAbilitySystem =
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwningPawn()))
	{
		return PawnAbilitySystem;
	}
	return UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwningPlayerState());
}

void UWidgetGate_OwnerTags::UpdateBinding()
{
	if (TagQuery.IsEmpty())
	{
		Unbind();
		return;
	}

	UAbilitySystemComponent* AbilitySystem = FindAbilitySystemComponent();
	if (AbilitySystem == BoundAbilitySystem.Get() && (AbilitySystem == nullptr || TagChangedHandle.IsValid()))
	{
		return;
	}

	Unbind();

	if (AbilitySystem == nullptr)
	{
		UE_LOG(LogWidgetGates, Verbose, TEXT("%s: no ability system component on the owning pawn or player state."),
			*GetPathName());
		return;
	}

	TagChangedHandle = AbilitySystem->RegisterGenericGameplayTagEvent().AddUObject(
		this, &UWidgetGate_OwnerTags::HandleTagChanged);
	BoundAbilitySystem = AbilitySystem;
}

void UWidgetGate_OwnerTags::Unbind()
{
	if (UAbilitySystemComponent* AbilitySystem = BoundAbilitySystem.Get())
	{
		AbilitySystem->RegisterGenericGameplayTagEvent().Remove(TagChangedHandle);
	}
	BoundAbilitySystem.Reset();
	TagChangedHandle.Reset();
}

void UWidgetGate_OwnerTags::Evaluate()
{
	if (TagQuery.IsEmpty())
	{
		SetOpen(true);
		return;
	}

	const UAbilitySystemComponent* AbilitySystem = BoundAbilitySystem.Get();
	const FGameplayTagContainer& OwnedTags =
		AbilitySystem ? AbilitySystem->GetOwnedGameplayTags() : FGameplayTagContainer::EmptyContainer;
	SetOpen(TagQuery.Matches(OwnedTags));
}

void UWidgetGate_OwnerTags::HandleTagChanged(const FGameplayTag Tag, const int32 NewCount)
{
	Evaluate();
}
