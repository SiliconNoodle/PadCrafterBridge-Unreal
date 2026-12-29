# PadCrafter Bridge 0.2 (Unreal Engine 5.7)

Imports PadCrafter layout URLs into Enhanced Input assets, and exports them back.

**Status:** the URL handling is compiled and tested outside Unreal.
The new 0.2 Unreal code has not been compiled or run yet.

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

Unchanged buttons keep their text exactly. Changed buttons take the action's label, and keyboard
and mouse icons follow their label. An export counts as a sync for the next import.

Project Settings > Plugins > PadCrafter Bridge has the shared-actions option.

Automation test: `PadCrafterBridge.RoundTrip`.

## What it creates
- `PC_<name>`: layout asset holding the whole URL and the last-import record.
- `IMC_<name>_<tab>`: one mapping context per tab.
- `IA_<label>`: input actions. Existing actions are matched by name first.

## Review window
Every gamepad change has a row, with a choice of Unreal or URL.

| Situation | Default |
| --- | --- |
| Only the URL changed | URL |
| Only Unreal changed | Unreal |
| Both changed | URL |

Assets are never deleted. Keyboard mappings in Unreal are left alone.

## Not yet
Reading or writing keyboard and mouse mappings in Unreal, chords, hold and tap triggers.
A renamed mapping context in the URL creates a new asset and leaves the old one in place.
