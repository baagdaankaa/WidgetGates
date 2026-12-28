// Copyright Bohdan Sofronii. All Rights Reserved.

#include "Misc/AutomationTest.h"
#include "WidgetGateTypes.h"

#if WITH_AUTOMATION_TESTS

namespace WidgetGateEvaluationSpec::Private
{
	constexpr EWidgetGateState Unknown = EWidgetGateState::Unknown;
	constexpr EWidgetGateState Closed = EWidgetGateState::Closed;
	constexpr EWidgetGateState Open = EWidgetGateState::Open;
	constexpr EWidgetGateMode All = EWidgetGateMode::All;
	constexpr EWidgetGateMode Any = EWidgetGateMode::Any;

	const TCHAR* ToString(const EWidgetGateState State)
	{
		switch (State)
		{
			case EWidgetGateState::Unknown:
			{
				return TEXT("Unknown");
			}
			case EWidgetGateState::Closed:
			{
				return TEXT("Closed");
			}
			case EWidgetGateState::Open:
			{
				return TEXT("Open");
			}
		}
		return TEXT("<invalid>");
	}

	/** Combines gate states into a group state the same way the panel does, applying the group's invert. */
	EWidgetGateState CombineGroup(
		const EWidgetGateMode Mode, const bool bInvert, const TConstArrayView<EWidgetGateState> GateStates)
	{
		const EWidgetGateState GroupState = UE::WidgetGates::Combine(Mode, GateStates);
		return bInvert ? UE::WidgetGates::Invert(GroupState) : GroupState;
	}
} // namespace WidgetGateEvaluationSpec::Private

BEGIN_DEFINE_SPEC(FWidgetGateEvaluationSpec, "WidgetGates.Evaluation",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

void TestState(const TCHAR* What, const EWidgetGateState Actual, const EWidgetGateState Expected)
{
	using namespace WidgetGateEvaluationSpec::Private;
	TestEqual(What, FString(ToString(Actual)), FString(ToString(Expected)));
}

END_DEFINE_SPEC(FWidgetGateEvaluationSpec)

void FWidgetGateEvaluationSpec::Define()
{
	using namespace UE::WidgetGates;
	using namespace WidgetGateEvaluationSpec::Private;

	Describe(TEXT("Combine All"), [this]()
	{
		It(TEXT("treats empty input as Open"), [this]()
		{
			TestState(TEXT("All[]"), Combine(All, {}), Open);
		});

		It(TEXT("is Open when every state is Open"), [this]()
		{
			TestState(TEXT("All[Open, Open, Open]"), Combine(All, { Open, Open, Open }), Open);
		});

		It(TEXT("is Closed when every state is Closed"), [this]()
		{
			TestState(TEXT("All[Closed, Closed]"), Combine(All, { Closed, Closed }), Closed);
		});

		It(TEXT("is Closed when any state is Closed"), [this]()
		{
			TestState(TEXT("All[Open, Closed]"), Combine(All, { Open, Closed }), Closed);
		});

		It(TEXT("lets Closed win over Unknown"), [this]()
		{
			TestState(TEXT("All[Closed, Unknown]"), Combine(All, { Closed, Unknown }), Closed);
			TestState(TEXT("All[Unknown, Closed]"), Combine(All, { Unknown, Closed }), Closed);
		});

		It(TEXT("is Unknown when Open is mixed with Unknown"), [this]()
		{
			TestState(TEXT("All[Open, Unknown]"), Combine(All, { Open, Unknown }), Unknown);
		});

		It(TEXT("is Unknown for a single Unknown"), [this]()
		{
			TestState(TEXT("All[Unknown]"), Combine(All, { Unknown }), Unknown);
		});
	});

	Describe(TEXT("Combine Any"), [this]()
	{
		It(TEXT("treats empty input as Open"), [this]()
		{
			TestState(TEXT("Any[]"), Combine(Any, {}), Open);
		});

		It(TEXT("is Open when every state is Open"), [this]()
		{
			TestState(TEXT("Any[Open, Open]"), Combine(Any, { Open, Open }), Open);
		});

		It(TEXT("is Closed when every state is Closed"), [this]()
		{
			TestState(TEXT("Any[Closed, Closed, Closed]"), Combine(Any, { Closed, Closed, Closed }), Closed);
		});

		It(TEXT("is Open when any state is Open"), [this]()
		{
			TestState(TEXT("Any[Closed, Open]"), Combine(Any, { Closed, Open }), Open);
		});

		It(TEXT("lets Open win over Unknown"), [this]()
		{
			TestState(TEXT("Any[Open, Unknown]"), Combine(Any, { Open, Unknown }), Open);
			TestState(TEXT("Any[Unknown, Open]"), Combine(Any, { Unknown, Open }), Open);
		});

		It(TEXT("is Unknown when Closed is mixed with Unknown"), [this]()
		{
			TestState(TEXT("Any[Closed, Unknown]"), Combine(Any, { Closed, Unknown }), Unknown);
		});

		It(TEXT("is Unknown for a single Unknown"), [this]()
		{
			TestState(TEXT("Any[Unknown]"), Combine(Any, { Unknown }), Unknown);
		});
	});

	Describe(TEXT("Invert"), [this]()
	{
		It(TEXT("swaps Open and Closed"), [this]()
		{
			TestState(TEXT("Invert(Open)"), Invert(Open), Closed);
			TestState(TEXT("Invert(Closed)"), Invert(Closed), Open);
		});

		It(TEXT("keeps Unknown"), [this]()
		{
			TestState(TEXT("Invert(Unknown)"), Invert(Unknown), Unknown);
		});
	});

	Describe(TEXT("Groups"), [this]()
	{
		It(TEXT("applies the group invert after combining"), [this]()
		{
			TestState(TEXT("!All[Open, Open]"), CombineGroup(All, true, { Open, Open }), Closed);
			TestState(TEXT("!Any[Closed, Closed]"), CombineGroup(Any, true, { Closed, Closed }), Open);
			TestState(TEXT("!All[Open, Unknown]"), CombineGroup(All, true, { Open, Unknown }), Unknown);
		});

		It(TEXT("inverts an empty group to Closed"), [this]()
		{
			TestState(TEXT("!All[]"), CombineGroup(All, true, {}), Closed);
		});

		It(TEXT("evaluates Any[ All[Open, Open], All[Invert(Open)] ] as Open"), [this]()
		{
			const EWidgetGateState First = CombineGroup(All, false, { Open, Open });
			const EWidgetGateState Second = CombineGroup(All, false, { Invert(Open) });
			TestState(TEXT("Any[All[Open, Open], All[!Open]]"), Combine(Any, { First, Second }), Open);
		});

		It(TEXT("is Closed when no group is Open"), [this]()
		{
			const EWidgetGateState First = CombineGroup(All, false, { Open, Closed });
			const EWidgetGateState Second = CombineGroup(All, false, { Invert(Open) });
			TestState(TEXT("Any[All[Open, Closed], All[!Open]]"), Combine(Any, { First, Second }), Closed);
		});

		It(TEXT("opens through an inverted group"), [this]()
		{
			const EWidgetGateState First = CombineGroup(All, false, { Open, Closed });
			const EWidgetGateState Second = CombineGroup(All, true, { Invert(Open) });
			TestState(TEXT("Any[All[Open, Closed], !All[!Open]]"), Combine(Any, { First, Second }), Open);
		});

		It(TEXT("stays Unknown while an undecided group could still open the entry"), [this]()
		{
			const EWidgetGateState First = CombineGroup(All, false, { Open, Unknown });
			const EWidgetGateState Second = CombineGroup(All, false, { Closed });
			TestState(TEXT("Any[All[Open, Unknown], All[Closed]]"), Combine(Any, { First, Second }), Unknown);
		});

		It(TEXT("requires every group to be Open in All mode"), [this]()
		{
			const EWidgetGateState First = CombineGroup(Any, false, { Closed, Open });
			const EWidgetGateState Second = CombineGroup(Any, true, { Closed });
			TestState(TEXT("All[Any[Closed, Open], !Any[Closed]]"), Combine(All, { First, Second }), Open);

			const EWidgetGateState Third = CombineGroup(Any, false, { Closed });
			TestState(
				TEXT("All[Any[Closed, Open], !Any[Closed], Any[Closed]]"), Combine(All, { First, Second, Third }), Closed);
		});
	});
}

#endif // WITH_AUTOMATION_TESTS
