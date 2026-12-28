// Copyright Bohdan Sofronii. All Rights Reserved.

#include "WidgetGateTypes.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(WidgetGateTypes)

EWidgetGateState UE::WidgetGates::Combine(const EWidgetGateMode Mode, const TConstArrayView<EWidgetGateState> States)
{
	if (States.IsEmpty())
	{
		return EWidgetGateState::Open;
	}

	// The state that decides the result on its own: Closed for All, Open for Any.
	const EWidgetGateState DecisiveState = Mode == EWidgetGateMode::All ? EWidgetGateState::Closed : EWidgetGateState::Open;

	bool bHasUnknown = false;
	for (const EWidgetGateState State : States)
	{
		if (State == DecisiveState)
		{
			return DecisiveState;
		}
		bHasUnknown |= State == EWidgetGateState::Unknown;
	}

	if (bHasUnknown)
	{
		return EWidgetGateState::Unknown;
	}
	return Mode == EWidgetGateMode::All ? EWidgetGateState::Open : EWidgetGateState::Closed;
}

EWidgetGateState UE::WidgetGates::Invert(const EWidgetGateState State)
{
	switch (State)
	{
		case EWidgetGateState::Open:
		{
			return EWidgetGateState::Closed;
		}
		case EWidgetGateState::Closed:
		{
			return EWidgetGateState::Open;
		}
		default:
		{
			return State;
		}
	}
}
