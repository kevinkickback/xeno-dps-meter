# Proposal for a built-in Party DPS meter in Monado Next

## Suggested issue text

Would you consider a built-in, opt-in Party DPS meter under **F1 → Cheats**? I have a working local prototype for the 2.0.0 Switch 2 Edition build. It shows each party member’s DPS, critical hit percentage, highest hit, and total damage. It keeps the last fight visible in the field and hides during menus and cutscenes. It supports keyboard and controller controls and saves the position.

The prototype ships as a source-only add-on that relinks the player’s existing game build. The source and the hook notes below are available under GPL-3.0-or-later if useful for an integrated version. The built-in implementation could use Monado Next’s existing renderer, input service, and profile settings so the meter ships with the normal launcher.

## Integration blueprint

### Event capture

- Keep the feature off by default. Add a built-in **Show Party DPS** setting under F1 → Cheats and use Monado Next’s normal persistence. Opening this UI should not start a fresh fight or change the active party.
- Use `MonadoDpsDamage` in [`src/xeno_dps.cpp`](../src/xeno_dps.cpp) as the reference for source and target filtering. The supported main NSO build is `BB7B2F62784F5FAA1282AA5F5C61EF168763DCD7`. The direct and linked observations are at main offsets `0x4FE470` and `0x4FC8A4`, beside the existing battle cheat sites. [`installer/monado-next/build.py`](../installer/monado-next/build.py) lists the verified guest instruction signatures. Preserve the existing cheat hooks and define whether the meter reports effective damage after gameplay modifiers.
- Record only positive party-to-enemy dispatches. Resolve actors using the battle roster and its `BTL_pclist` row. Keep counters for each actor’s total, maximum event, damaging hit count, and critical hit count. The prototype uses the native result’s bit 8, which the game's damage HUD copies into its critical-animation flag. Misses and zero-damage events are excluded. Label totals as dispatched damage until HP deltas, overkill, and indirect effects have been checked.
- Use the native battle begin, leave, and result transitions to reset and freeze an encounter. The prototype has a 4.5-second idle fallback when those transitions are missing. Prefer authoritative encounter state for extended gaps, cutscenes, and waves. Average DPS uses a common elapsed time for every party member.

### Rendering and controls

- Render via Monado Next's existing F1/ImGui renderer. Use the prototype’s compact panel, character styles, and layout order **DPS → Crit % → Highest hit → Total** as a reference. Anchor relative to the game viewport, hide using the game's field HUD state, and retain the last fight until the next encounter. The add-on’s separate Win32 overlay window is a reference implementation for rendering outside the runtime.
- Integrate shortcuts with the runtime’s input mapping and focus checks so menu actions and game input keep their normal behavior. The prototype uses F8 to show or hide, F9 plus arrows to move, and a controller stick-click tap or hold with D-pad movement. Keep temporary visibility separate from the saved setting that enables recording. Make the position persistent and offer a reset to the lower-left corner if that fits the existing settings UI.
- Consider a per-build hook descriptor in the existing build configuration. Validate the guest build ID and required hooks before exposing the option. Built-in integration can remove the add-on’s no-op cheat entry, executable swap, and launcher marker updates.

### Suggested acceptance checks

1. With the setting off, verify normal input, combat, and rendering. Enable it after loading a profile and confirm that repeated launcher sessions persist the setting and position.
2. Compare auto-attacks, multi-hit Arts, reflected or linked damage, criticals, misses, and overkill with the game’s damage display. Confirm that direct and linked events are counted once.
3. Test consecutive fights, target switches, long gaps between hits, party swaps, and the transition back from shops, pause menus, and cutscenes. Check the main story and Future Connected.
4. Confirm keyboard and controller placement in windowed and fullscreen modes. Check resized windows, focus changes, the F1 overlay, and the button release that exits movement mode.
5. Reject unsupported game builds cleanly. Leave predictive aggro out until the engine exposes verified per-enemy threat values and its target-switch rule.

Offline development checks covered accumulation, native flags, guest input filtering, rendering, and placement. The source-only package was also installed and uninstalled from a fresh extraction against an isolated copy of a 0.1.7 setup. See [`src/xeno_dps.cpp`](../src/xeno_dps.cpp) for behavior and [`installer/monado-next/build.py`](../installer/monado-next/build.py) for hook registration in the prototype.
