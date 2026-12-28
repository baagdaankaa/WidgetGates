# Widget Gates

Widget Gates is an Unreal Engine plugin that shows and hides UMG widgets based on conditions you set up in data
assets, with no Blueprint logic in your HUD.

You list widgets in a **Widget Gate Set** data asset and attach **gates** to each one. Gates are small condition
objects, such as "the player has the `State.Dead` gameplay tag". A **Gated Overlay** placed in your Widget Blueprint
creates each widget while its conditions are met. When they stop being met, it destroys or collapses the widget.

```
WBP_HUD
└── GatedOverlay                    GateSets = [DA_HUD_Gates]
    ├── (children added in the Designer)
    ├── WBP_AmmoCounter             shown while the player has Weapon.Equipped
    └── WBP_DeathScreen             shown while the player has State.Dead
```

## Contents

- [Installation](#installation)
- [Getting started](#getting-started)
- [Core concepts](#core-concepts)
- [Guides](#guides)
  - [Combining conditions](#combining-conditions)
  - [Keeping a widget alive while hidden](#keeping-a-widget-alive-while-hidden)
  - [Preloading widget classes](#preloading-widget-classes)
  - [Previewing in the UMG Designer](#previewing-in-the-umg-designer)
  - [Reacting to created widgets](#reacting-to-created-widgets)
  - [Writing a custom gate in Blueprint](#writing-a-custom-gate-in-blueprint)
  - [Writing a custom gate in C++](#writing-a-custom-gate-in-c)
- [Reference](#reference)
- [Troubleshooting](#troubleshooting)
- [Running the tests](#running-the-tests)
- [License](#license)

## Installation

**Requirements:** Unreal Engine 5.8 (the version the plugin is developed against) and a C++ project, because the
plugin is distributed as source.

1. Copy or clone this repository into your project's `Plugins/` folder. The plugin itself is in the `WidgetGates/`
   subfolder, the one that contains `WidgetGates.uplugin`.
2. Regenerate project files and build the editor target.
3. Enable **Widget Gates** in *Edit → Plugins*, or add it to your `.uproject`:

   ```json
   "Plugins": [
       { "Name": "WidgetGates", "Enabled": true }
   ]
   ```

   The plugin turns on `GameplayAbilities` as well, because the built-in Owner Tags gate needs it.

4. *(C++ only)* If you write gates or subclass the overlay in C++, add the modules to your `Build.cs`:

   ```csharp
   PrivateDependencyModuleNames.AddRange(new string[]
   {
       "WidgetGates",          // UWidgetGate, UWidgetGateSet, UGatedOverlay
       "WidgetGatesGameplay",  // only if you use or extend UWidgetGate_OwnerTags
   });
   ```

The plugin is split into three modules:

| Module                | Type         | Contents                                                       |
|-----------------------|--------------|----------------------------------------------------------------|
| `WidgetGates`         | Runtime      | Gate base class, gate sets, Gated Overlay, evaluation logic    |
| `WidgetGatesGameplay` | Runtime      | Gates built on gameplay systems: Owner Tags (Gameplay Ability System) |
| `WidgetGatesTests`    | UncookedOnly | Automation tests                                               |

## Getting started

This walkthrough shows a death screen while the player's ability system component has the `State.Dead` tag. You
need a pawn or player state with an `AbilitySystemComponent`, and a HUD Widget Blueprint that you add to the
viewport with an owning player.

### Step 1: Create a gate set

1. In the Content Browser, right-click and choose *Miscellaneous → Data Asset*.
2. Pick **Widget Gate Set** as the class and name the asset `DA_HUD_Gates`.

### Step 2: Add an entry

Open `DA_HUD_Gates` and add an element to **Entries**:

1. Set **Widget Class** to your death screen widget, for example `WBP_DeathScreen`.
2. Under **Conditions**, add an element to **Groups**.
3. In that group, add an element to **Gates** and pick **Owner Tags** from the class dropdown.
4. Set the gate's **Tag Query** to *Any Tags Match: `State.Dead`*.

Leave everything else at its default for now.

### Step 3: Add a Gated Overlay to your HUD

1. Open your HUD Widget Blueprint.
2. Search the Palette for **Gated Overlay** and drag it into the hierarchy. Usually you'll want it to fill the
   whole screen.
3. In the Details panel, add `DA_HUD_Gates` to **Gate Sets**.

### Step 4: Play

Start Play In Editor. Once the player gets the `State.Dead` tag, `WBP_DeathScreen` is created inside the overlay.
When the tag is removed, the widget is removed again.

Nothing else is required. The overlay starts its gates when its Slate widget is built and stops them when it
releases its Slate resources. If the player respawns into a new pawn, the gate looks up the new pawn's ability
system component on its own.

## Core concepts

### Gate

A gate is one condition. While it is running, it reports one of three states:

| State     | Meaning                                                    |
|-----------|------------------------------------------------------------|
| `Unknown` | Not decided yet, for example before the gate has evaluated |
| `Closed`  | The condition isn't met                                    |
| `Open`    | The condition is met                                       |

**Only `Open` shows a widget.** Every gate has an **Invert** checkbox that swaps `Open` and `Closed`. `Unknown`
stays `Unknown` when inverted.

### Gate set

A `UWidgetGateSet` is a data asset holding a list of **entries**. An entry is one widget class plus the conditions
that show it and its layout in the overlay.

The gates you configure in a set are **templates**. Every overlay makes its own copies and runs those, so you can
use the same set in any number of widgets and for any number of local players.

### Gated Overlay

`UGatedOverlay` is a normal UMG Overlay that also creates the widgets of its gate sets:

- It **activates** when its Slate widget is built at runtime: it copies the gates, starts them and creates the
  widgets whose entries are `Open`.
- It **deactivates** when it releases its Slate resources, normally once the HUD has been removed and its Slate
  widget is released. It stops the gates and removes the widgets it created. If the overlay is instead destroyed by
  garbage collection without a normal teardown, it only drops its gates without running their deactivation code
  (see [Rules for gates](#rules-for-gates)).
- Children you add yourself in the Designer stay where they are. Gated widgets are always placed after them.

### Player context

Gates get their player from the user widget that contains the overlay. Gated widgets are created with that user
widget as their owner, so they have the same owning player. Make sure your HUD is created with an owning player,
for example with `CreateWidget(PlayerController, ...)`.

## Guides

### Combining conditions

An entry has the structure **entry → groups → gates**:

- The gates in a group are combined with the group's **Mode**.
- A group can be inverted as a whole with its **Invert** checkbox.
- The entry combines its groups with its own **Mode**.

| Mode  | Result                                                                                           |
|-------|--------------------------------------------------------------------------------------------------|
| `All` | `Closed` if any input is `Closed`, otherwise `Unknown` if any input is `Unknown`, otherwise `Open` |
| `Any` | `Open` if any input is `Open`, otherwise `Unknown` if any input is `Unknown`, otherwise `Closed`   |

An empty list counts as `Open` in both modes. An entry without any groups is therefore always shown, which works
well for widgets that should simply always be in the overlay.

**Example:** show a revive prompt while the player is downed but not yet dead, or at any time in a debug mode.

```
Entry: WBP_RevivePrompt          Mode = Any
├── Group 1                      Mode = All
│   ├── Owner Tags               Tag Query: State.Downed
│   └── Owner Tags  (Invert)     Tag Query: State.Dead
└── Group 2                      Mode = All
    └── Owner Tags               Tag Query: Debug.ShowAllPrompts
```

This reads as `(Downed AND NOT Dead) OR DebugShowAllPrompts`.

`Unknown` is handled conservatively. While a gate hasn't reported yet, its widget only appears if the other
conditions already decide the result. In the example above, if Group 2 is `Open`, the prompt is shown even while
Group 1 is still `Unknown`.

### Keeping a widget alive while hidden

By default a widget is destroyed when its entry stops being `Open` and a new one is created when it opens again.
Set the entry's **When Unmet** to **Collapse** to keep the widget instead:

- The widget is set to `Collapsed` instead of being removed.
- When the entry opens again, the widget gets back the visibility it had before it was collapsed.

Use **Collapse** for widgets that are expensive to construct, that run animations or that need to keep their
internal state, such as a scoreboard keeping its scroll position.

The widget is only kept while the overlay stays active. If the overlay deactivates, for example because the HUD is
removed and added again, all gated widgets are recreated from scratch.

### Preloading widget classes

**Widget Class** is a soft reference, so the class is loaded asynchronously the first time the entry opens. That
keeps memory low, but the widget appears with a short delay the first time.

Turn on **Preload** for widgets that open later and must appear without delay, like hit markers. Their classes
start loading as soon as the overlay activates, so they're usually ready by the time the entry opens. An entry that
is already `Open` when the overlay activates still waits for its class to load. If an entry closes again before its
class has loaded, nothing is created.

### Previewing in the UMG Designer

Gates don't run in the Designer, so by default your gated widgets are invisible while you lay out the HUD. Turn on
**Preview In Editor** on an entry to show its widget in the Designer anyway. Its layout settings are applied too.

- The preview updates when you edit an assigned gate set.
- Preview widgets are never saved into your Widget Blueprint.
- The setting has no effect at runtime.

If previews would end up containing each other (widget `A` previews `B` and `B`'s overlay previews `A`), the
recursive entry is skipped and a warning is logged.

### Reacting to created widgets

To initialize a gated widget after it's created, for example to pass it a reference or play an intro animation,
bind **On Gated Widget Added** on the overlay. It passes the new widget and its overlay slot.

`Get Gated Widgets` returns all widgets the overlay has created, including collapsed ones, in configured order.

In C++, subclass `UGatedOverlay` and override `NativeOnGatedWidgetAdded`, which runs before the delegate is
broadcast.

### Writing a custom gate in Blueprint

1. Create a Blueprint class and pick **Widget Gate** as the parent.
2. Add the variables you want to configure and make them *Instance Editable*. They appear inline in the gate set.
3. Implement the events:

   | Event                  | When it fires                                                         | What to do                                                  |
   |------------------------|-----------------------------------------------------------------------|-------------------------------------------------------------|
   | **On Activated**       | The overlay starts the gate                                            | Bind to what you watch, evaluate, call **Set Open**         |
   | **On Context Changed** | The owning player's pawn changed (either pawn can be null)              | Rebind to the new pawn. **On Refresh** fires right after it |
   | **On Refresh**         | **Refresh** was called, or right after **On Context Changed**          | Evaluate again and call **Set Open**                        |
   | **On Deactivated**     | The overlay stops the gate                                             | Unbind everything you bound in **On Activated**             |

4. When something your gate watches changes, call **Refresh** from the event handler, or call **Set Open**
   directly.

These nodes are available inside a gate: **Set Open**, **Refresh**, **Get Owning Widget**, **Get Owning Player**,
**Get Owning Pawn** and **Get Owning Player State**. Gates also have a world, so nodes such as timers work.

**Example:** a gate that is open while the owning character is in the air.

- **On Activated** and **On Refresh**: get the owning pawn, cast it to Character, and call **Set Open** with its
  Character Movement's *Is Falling*. If there is no character, call **Set Open** with `false`.
- To react as soon as the character jumps or lands, bind the character's **Movement Mode Changed Delegate** and call
  **Refresh** from the handler:
  - in **On Activated**, bind it on the current character;
  - in **On Context Changed**, unbind it from *Old Pawn* and bind it on *New Pawn*;
  - in **On Deactivated**, unbind it from the current character.

### Writing a custom gate in C++

Subclass `UWidgetGate` and override the native hooks. Each base version fires the matching Blueprint event, so:

- call `Super` **last** in `NativeOnActivated`, `NativeOnContextChanged` and `NativeOnRefresh`,
- call `Super` **first** in `NativeOnDeactivated`.

That way a Blueprint subclass of your gate always runs against fully set up native state.

```cpp
// WidgetGate_HasPawn.h
#pragma once

#include "WidgetGate.h"
#include "WidgetGate_HasPawn.generated.h"

/** Open while the owning player possesses a pawn. */
UCLASS(meta = (DisplayName = "Has Pawn"))
class UWidgetGate_HasPawn : public UWidgetGate
{
	GENERATED_BODY()

protected:
	virtual void NativeOnActivated() override
	{
		Evaluate();
		Super::NativeOnActivated();
	}

	virtual void NativeOnRefresh() override
	{
		Evaluate();
		Super::NativeOnRefresh();
	}

private:
	void Evaluate()
	{
		SetOpen(GetOwningPawn() != nullptr);
	}
};
```

A pawn change already triggers a refresh, so this gate doesn't need any bindings. For a gate that watches
something else, see `UWidgetGate_OwnerTags` in the `WidgetGatesGameplay` module: it binds in
`NativeOnActivated`, rebinds in `NativeOnRefresh` and unbinds in `NativeOnDeactivated`.

### Rules for gates

- **Always report a result.** A gate that never calls `SetOpen` stays `Unknown`, so it can never open its widget.
  The widget only appears if the entry's other conditions decide the result without that gate.
- **`SetOpen` only works while the gate is active.** Calls on the templates in the gate set or inside
  `OnDeactivated` are ignored.
- **Use weak bindings only** (`AddUObject`, `AddDynamic`, UObject timers). If the overlay is garbage-collected
  without being torn down normally, `OnDeactivated` doesn't run, and weak bindings become harmless on their own.
- **Don't apply Invert yourself.** `GetState()` already includes it.

## Reference

### Entry properties (`FWidgetGateEntry`)

| Property              | Default   | Description                                                                           |
|-----------------------|-----------|---------------------------------------------------------------------------------------|
| **Widget Class**      | none      | Widget created while the entry is `Open`. Entries without a class are skipped.        |
| **Preload**           | off       | Load the class when the overlay activates instead of when the entry first opens.      |
| **When Unmet**        | Destroy   | `Destroy` removes the widget; `Collapse` keeps it and collapses it.                   |
| **H Align / V Align** | Fill      | Alignment of the widget's overlay slot.                                               |
| **Padding**           | 0         | Padding of the widget's overlay slot.                                                 |
| **Preview In Editor** | off       | Show the widget in the UMG Designer regardless of its gates.                          |
| **Mode**              | All       | How the entry combines its groups.                                                    |
| **Groups**            | empty     | Condition groups. No groups means the widget is always shown.                         |

### Group properties (`FWidgetGateGroup`)

| Property   | Default | Description                                                     |
|------------|---------|-----------------------------------------------------------------|
| **Mode**   | All     | How the group combines its gates. An empty group is `Open`.     |
| **Invert** | off     | Swap `Open` and `Closed` for the group's combined result.       |
| **Gates**  | empty   | Gate templates, edited inline. Empty slots are ignored.         |

### Gated Overlay (`UGatedOverlay`)

| Member                       | Kind                | Description                                                         |
|------------------------------|---------------------|---------------------------------------------------------------------|
| `GateSets`                   | Property            | Gate sets shown by this overlay. Entries of earlier sets come first. |
| `OnGatedWidgetAdded`         | Event               | Fires after a gated widget was created and added.                   |
| `GetGatedWidgets()`          | Function            | Widgets the overlay created, including collapsed ones, in order.    |
| `NativeOnGatedWidgetAdded()` | C++ virtual         | Runs before `OnGatedWidgetAdded` is broadcast.                      |

Gated widgets are ordered by gate set first and then by entry, no matter in which order they open. Later children
of an overlay are drawn on top, so put background widgets in earlier entries.

### Gate (`UWidgetGate`)

| Member                                                                  | Description                                                |
|-------------------------------------------------------------------------|------------------------------------------------------------|
| `bInvert`                                                               | Swap `Open` and `Closed` for this gate.                    |
| `SetOpen(bool)`                                                         | Report the result. Ignored while inactive.                 |
| `Refresh()`                                                             | Ask the gate to re-evaluate (calls `OnRefresh`).           |
| `GetOwningWidget()`                                                     | User widget that contains the overlay.                     |
| `GetOwningPlayer()` / `GetOwningPawn()` / `GetOwningPlayerState()`      | Player context of that widget. Any of these can be null.   |
| `GetState()`                                                            | Current state with `bInvert` applied.                      |
| `OnActivated` / `OnContextChanged` / `OnRefresh` / `OnDeactivated`      | Blueprint events; `Native*` versions for C++.              |

### Built-in gates

#### Owner Tags (`UWidgetGate_OwnerTags`, module `WidgetGatesGameplay`)

`Open` while the owning player's gameplay tags match **Tag Query**.

- Looks for the ability system component on the owning pawn first, then on the player state, the same way
  `UAbilitySystemGlobals::GetAbilitySystemComponentFromActor` does (so `IAbilitySystemInterface` is respected).
- Looks again on activation, whenever the pawn changes and whenever the gate is refreshed.
- Re-evaluates whenever a tag on that component changes.
- Without an ability system component, the query is matched against no tags.
- An empty query is always `Open`.

### Evaluation from C++

The combination rules are available in `WidgetGateTypes.h`:

```cpp
EWidgetGateState UE::WidgetGates::Combine(const EWidgetGateMode Mode, const TConstArrayView<EWidgetGateState> States);
EWidgetGateState UE::WidgetGates::Invert(const EWidgetGateState State);
```

## Troubleshooting

All plugin messages go to the `LogWidgetGates` category. For details about individual gates, such as ignored
`SetOpen` calls or a missing ability system component, raise the verbosity with the console command
`Log LogWidgetGates Verbose`.

**My widget never appears.**

- Check that the entry has a **Widget Class**. Entries without one are skipped with a warning.
- Check that every gate calls `SetOpen`. A gate that never reports stays `Unknown`, and in an `All` group that
  keeps the widget hidden.
- Check that the HUD has an owning player. Without one, gates have no player or pawn to look at. The log warns
  if the overlay isn't inside a user widget at all.
- Look for *failed to load widget class* in the log.

**The Owner Tags gate stays closed.**

- Make sure the pawn or the player state has the ability system component, or returns it through
  `IAbilitySystemInterface`.
- The component is only looked up on activation, on a pawn change and on refresh. If it shows up later without a
  pawn change, for example when the player state replicates to a client after the HUD was built, create the HUD
  once the component is available, or subclass the gate and call `Refresh` when the component arrives.
- With `Verbose` logging, the gate reports when it can't find an ability system component.

**A gated widget is drawn behind or in front of the wrong thing.**

Gated widgets always come after the children added in the Designer, ordered by gate set and then by entry. Reorder
the entries, or put the overlay at a different place in your hierarchy.

**A collapsed widget comes back with the wrong visibility.**

With **When Unmet = Collapse**, the visibility the widget had right before collapsing is restored. If you change
its visibility while it's collapsed, that change is overwritten when it opens again.

## Running the tests

The evaluation logic is covered by the automation spec `WidgetGates.Evaluation`. Run it from *Tools → Session
Frontend → Automation*, or from the command line:

```
UnrealEditor-Cmd.exe <Project>.uproject -ExecCmds="Automation RunTests WidgetGates; Quit" -unattended -nullrhi
```

## License

MIT. See [LICENSE](LICENSE).
