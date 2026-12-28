// Copyright Bohdan Sofronii. All Rights Reserved.

#pragma once

#include "GameplayTagContainer.h"
#include "UObject/WeakObjectPtr.h"
#include "WidgetGate.h"
#include "WidgetGate_OwnerTags.generated.h"

class UAbilitySystemComponent;

/**
 * Open while the owning player's gameplay tags match a query.
 *
 * The ability system component is looked up on the owning pawn first, then on the player state, and is looked up
 * again whenever the pawn changes. Without an ability system component the query is matched against no tags.
 * An empty query is always Open.
 */
UCLASS(meta = (DisplayName = "Owner Tags"))
class WIDGETGATESGAMEPLAY_API UWidgetGate_OwnerTags : public UWidgetGate
{
	GENERATED_BODY()

protected:
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual void NativeOnRefresh() override;

	/** Query matched against the owned gameplay tags of the owner's ability system component. Empty means Open. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Owner Tags")
	FGameplayTagQuery TagQuery;

private:
	UAbilitySystemComponent* FindAbilitySystemComponent() const;
	void UpdateBinding();
	void Unbind();
	void Evaluate();
	void HandleTagChanged(const FGameplayTag Tag, const int32 NewCount);

	TWeakObjectPtr<UAbilitySystemComponent> BoundAbilitySystem;
	FDelegateHandle TagChangedHandle;
};
