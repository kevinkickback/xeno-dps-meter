# Xeno Combat Tools for Monado Next

## Normal Monado Next launcher

Run **Install Xeno Combat Tools.cmd** with Monado Next 0.1.7 closed and its Switch 2 Edition 2.0.0 game already built. On the first install, the installer verifies the build and relinks a small DLL loader using local game objects. It imports the **Xeno Combat Tools** package into the active custom profile. If the launcher is set to **Vanilla**, the installer creates a **DPS Meter** profile that can be selected in **Mods & cheats**.

1. In Monado Next, select the profile containing **Xeno Combat Tools**. Leave the package checked under **Mods & cheats → Installed packages**, then click **Play game**.
2. Open **F1 → Cheats → Xeno Combat Tools** and enable **Show DPS Meter**, **Show Combo Arts Cooldowns**, or **Quick Arts** independently. **Quick Arts** bundles the diamond palette, mapped prompts and direct Art controls into one live toggle; turning it off restores the stock layout and controls. No separate Art INI settings are needed on Monado Next. The toggles start off on a fresh install. The **Vanilla** profile leaves tracking off.
3. Run **Uninstall Xeno Combat Tools.cmd** to restore the original EXE and its launcher hook marker. The backup is under `Game files/monado-data/party-dps`.

In **Installed packages**, the **Xeno Combat Tools** checkbox controls whether the package loads the next time you play. The indented entries show the profile's saved settings. Use F1 to change them.

The loader uses declarative nxrecomp sites and forwards stock handlers before the mod DLL. Compatible updates replace only `xeno-combat-tools.dll` and its checksum. The installer detects supported older linked installs, backs them up and restores their verified original executable before applying the loader; unknown executable/DLL changes stop the upgrade. Other profile packages and selections are retained. It includes all support files and generates the compatible import library locally; it does not launch the game or change the runtime DLL. See [DLL updates and migration](dll-mod.md) and [native hook integration](native-hooks.md). Monado Next itself normally syncs its bundled DLL at launch if the installed copy differs. Reinstall the meter if a Monado Next rebuild restores the compatible original executable. An updated game or launcher build needs its own compatibility check.

If F1 enables the cheat and the meter remains hidden, `Game files/monado-dps-status.tsv` records profile, window, and visibility changes. The regular launcher uses the main `Game files/save` folder.

## Overlay controls

- **Tap L3 + R3 together** while the panel is locked or press **F8** to show or hide it. The meter keeps recording during a temporary hide.
- **Hold L3 + R3 together** for about two-thirds of a second to unlock the panel. Move it with the **D-pad** and press the game's **B / Cancel** button to lock it. You can also hold both stick clicks again to lock. The meter handles the D-pad during controller move mode.
- **F9** unlocks the panel during gameplay. Move it with the arrow keys, then press **F9** again to lock it. The position saves as you move. Menus restore the normal arrow-key controls.
- The meter shows **DPS**, **Crit %**, **Highest** single hit, and **Total** damage for the current or last fight. **Crit %** is the share of recorded damage events flagged as critical by the game. A multi-hit Art can contribute multiple events. Misses and zero-damage events are excluded.
- Rows rank contributors by DPS over the same fight duration. The leader fills the bar and each other bar animates toward that character's share of the leader's total.
- Each character has a colored dot beside their name in both sections, and their damage bar matches it. Unidentified contributors use blue-gray.
- The meter appears in the field and during fights once the party is loaded or the game reports party damage in the current area. It hides at the title screen, during map loads, and in native fullscreen menus such as the pause, party, and shop screens. Visibility follows the game's active screen.
- The meter hides during cutscenes and dialogue detected by the game's event state and returns when the event ends. Set `HideDuringEvents=0` in `Game files/monado-dps.ini` and relaunch to keep it visible during those scenes.
- The panel keeps the last totals when it hides and restores them when you resume gameplay. Native battle results close the fight when available. The fallback closes it after 4.5 seconds without a tracked hit, which can split a fight during a long gap between hits. The displayed timer stops advancing with the last hit.
- Edit `Game files/monado-dps.ini` and relaunch to choose `Theme=native` for standard spacing or `Theme=compact` for tighter rows. `Opacity` ranges from 100 to 255. Set `X=-2` and `Y=-1` to reset the panel to the lower-left corner.

The meter reads the direct and linked damage dispatches used by Monado Next's battle cheats. It looks up each contributing actor in the game's battle roster and uses the character row where it can be resolved. Numbered labels are retained for unrecognized actors. This prototype measures damage dispatches, including possible overkill. [Monado Next battle hooks](https://github.com/danekon1/monado-next/blob/main/patches/interface-runtime.patch#L222) · [Character rows](https://xenobladedata.github.io/xb1de/bdat/bdat_common/BTL_pclist.html)

The meter has no aggro warning. The damage dispatches and the target-change message do not provide a verified threat margin against the enemy's current target. A predictive warning needs the enemy's per-party threat values and the game's target-switch rule.
