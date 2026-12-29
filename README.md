# PadCrafter Bridge 0.1 (Unreal Engine 5.7)

Imports a PadCrafter layout URL into Enhanced Input assets.

**Status:** the URL parser and merge rules are compiled and tested outside Unreal.
The Unreal code has not been compiled or run yet.

## Install
1. Copy the `PadCrafterBridge` folder into your project's `Plugins` folder.
2. Build the project from your IDE (a C++ toolchain is required).
3. Try it on a test project or a committed branch first.

## Use
1. Tools > Import PadCrafter URL.
2. Paste the URL, choose a `/Game` folder and a layout name, then click Preview.
3. Click Import, answer any questions, then save the changed assets.

Project Settings > Plugins > PadCrafter Bridge has the shared-actions option.

Automation test: `PadCrafterBridge.RoundTrip`.

## What it creates
- `PC_<name>`: layout asset holding the whole URL and the last-import record.
- `IMC_<name>_<tab>`: one mapping context per tab.
- `IA_<label>`: input actions. Existing actions are matched by name first.

## Re-import
| Situation | Result |
| --- | --- |
| Only the URL changed | Applied |
| Only Unreal changed | Kept |
| Both changed | You are asked |

Assets are never deleted. Mappings on keys the layout has never used are left alone.

## Not yet
Keyboard and mouse bindings, chords, hold and tap triggers, export to URL.
A renamed tab creates a new context and leaves the old one in place.
