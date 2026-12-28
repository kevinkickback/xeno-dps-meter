# Direct diamond Arts

Branch: `feature/xc3-diamond-direct-arts`. This branch provides eight immediate Art shortcuts and two diamonds using XC1's native Art clips. The separate layered-control branch has been retired; the legacy D-pad hold implementation has been removed.

## Controls and native presentation

Monado Next uses **F1 → Cheats → Xeno Combat Tools → Quick Arts** as the single switch for direct controls, mapped prompts and diamond layout; recomp INI control overrides are ignored on Monado. Turning the toggle off restores the stock row and native input. Recomp retains `DirectArts=1` and `DiamondArts=1` as defaults in `xeno-dps.ini`. Both diamonds show mapped button prompts using the installed game's artwork, placed slightly over the Art icons. Missing artwork falls back to text.

The left diamond uses D-pad Left/Up/Down/Right. The right diamond uses the corresponding face-button positions. Equipment changes follow the native visual-to-slot table. The individual D-pad glyph cells are 24/22/23/25, respectively; combined-direction glyphs are unsuitable for Up and Down.

Either trigger alone releases direct controls for the native modifier controls. Holding both triggers focuses the center without confirming it, closes stock modifier menus, and permits native Up/Down and confirm input for Talent, Monado, Engage and other center actions. This bypass remains until both triggers are released. Held buttons must be released before they can become direct casts again.

Timing circles and quest-result popups hand off all shortcut buttons and hide prompts. A live, visible native B interaction prompt reserves only the B shortcut, leaving the other seven usable. Proximity to an ally alone does not reserve B. Native target cycling remains unchanged.

## Native integration

Callbacks use declarative nxrecomp sites and the upstream hook registry through a stock-first linked bridge on both targets. See [native hook integration](native-hooks.md) for installer behavior, compatibility checks and rollback context.

The constructor captures the four clips per Art even while Quick Arts is off. The palette update refreshes their additional translation when the toggle changes, after checking that the live view still owns the captured Command_mc object. Native `0x79F600` sets this translation, so disabling writes zero rather than subtracting previous offsets. Backdrop animation composition uses the same feature gate. Repeated frames do not accumulate offsets or repeat the transition. The profile selection is polled every 250 ms.

Direct input selects a visual slot, refreshes the cursor and submits one native confirm. The game retains cooldown, range, target, queue, damage and animation validation. Held buttons do not repeat. Ambiguous shortcut chords, palette changes, stale requests and focus transitions cancel requests. Ordinary requests expire after 120 ms; the navigation-only center request allows 750 ms to survive camera-lock release.

The approach state can precede palette phase 1. `NativeBattleFocus` resolves the player's component using the native world module index at `0x7100BD33E8`, then reads bit 0 at component + `0x7d0`. Native Engage (`0x8003`) sets this flag via `0x59B520`; disengage (`0x8002`) clears it. `0x61CC30` resolves the module, whose `+0x40` component pointer includes an eight-byte adjustment. Signatures cover the resolver and native flag set/clear sites. Phase 0 is eligible only with this flag set; phases 1–4 retain the existing palette restrictions. This permits direct input during approach without a latched synthetic combat state or an attack-distance requirement.

Native party/camera setters at `0x2D19F0` and `0x2D1A70` publish live palette routing. The held center chord owns both triggers across those setters so it cannot leak into the bike menu. Timing and modal guards still take priority.

Contextual B detection uses the native action-prompt lifecycle (`0x33CF00`, `0x33C7F0`), active slot flags, callback, visible view, and matching command. Quest-result detection uses the native result-view lifecycle (`0x293950`, `0x294020`, `0x2940A0`). Input is not released merely because a help timer or nearby ally exists.

## XC3 reference

The local XC3 package's generated code references separate class/master/Talent display groups near `0x8A6940` and button on/off icon paths near `0x8A5784`–`0x8A5A90`. These supported the spatial layout concept but did not identify XC3's execution functions. This implementation uses XC1 clips, state visuals, assets and confirmation processing. No XC3 battle code or assets are transplanted.

## Verification and remaining gameplay checks

Run `tools/check_controls.py --install <recomp-game-folder>` for assertion-enabled regressions covering direct mappings, held-button edges, modifiers, center focus, timing-circle and contextual B guards, quest results, native approach phase, damage, cooldowns and diamond placement. `tests/arts-glyph-check.cpp` decodes installed native atlases and checks transparency, distinct symbols and the highlighted directional component for Switch, Xbox and PlayStation glyphs.

Both target installers verify guest signatures and runtime compatibility before compiling and linking their adapters. Generated code, native game assets and executables remain local build outputs.

Gameplay acceptance remains necessary: engage from outside attack range and use an aura before approaching; try both trigger orders and center selection; check all four D-pad glyphs; confirm timing circles, visible ally B interactions and quest results; exercise all characters, remapped controls, Chain Attacks, visions and Future Connected. Synthetic regressions do not establish complete gameplay compatibility.
