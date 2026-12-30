# PadCrafter Bridge 0.3 (Unreal Engine 5.7)

Imports PadCrafter layout URLs into Enhanced Input assets, and exports them back.

## Install
1. Copy the `PadCrafterBridge` folder into your project's `Plugins` folder.
2. Build the project from your IDE (a C++ toolchain is required).
3. Try it on a test project or a committed branch first.

## Import
1. Tools > Import PadCrafter URL.
2. Paste the URL, choose a `/Game` folder and a layout name, then click Review and Import.
3. Pick a side for each change, click Apply, then save the changed assets.

## Export
1. Tools > Export PadCrafter URL.
2. Pick an existing layout, or choose New layout and tick its mapping contexts.
3. Click Export and Copy, then save the layout asset.

Unchanged inputs keep their text exactly. Changed ones take the action's label. Keys mapped to an
action with no gamepad button go on a free custom button. An export counts as a sync for the next import.

Project Settings > Plugins > PadCrafter Bridge has the shared-actions option.

Automation test: `PadCrafterBridge.RoundTrip`.

## What it creates
- `PC_<name>`: layout asset holding the whole URL and the last-import record.
- `IMC_<name>_<tab>`: one mapping context per tab.
- `IA_<label>`: input actions. Existing actions are matched by name first.

## Review window
Every change has a row, with a choice of Unreal or URL.

| Situation | Default |
| --- | --- |
| Only the URL changed | URL |
| Only Unreal changed | Unreal |
| Both changed | URL |

## Keyboard, mouse, chords and triggers
| In the URL | In Unreal |
| --- | --- |
| Key or mouse icon | Mapping on the same action |
| W A S D or arrows on a stick | 2D action with swizzle and negate modifiers |
| `A#B` chord, `CTRL+E`, mouse modifiers | Chorded Action trigger |
| Click and drag icons | Mouse movement chorded on that button |
| `(Hold)`, `(Tap)`, `(Dbl Tap)` | Hold, Tap, Repeated Tap triggers |

A comma-separated label is split into actions only if it has one of those markers. Ctrl, Shift,
Alt and unbound holding buttons get helper actions named `IA_Modifier_*`.

Some icons have no Unreal equivalent, such as mouse movement on a button. They stay in the URL.
Assets are never deleted. A renamed mapping context in the URL creates a new asset and leaves the old one.
