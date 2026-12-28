![Xeno Combat Tools: Quick Arts diamond palette, party damage meter and companion Art cooldowns](images/header.png)

## ✨ Features

- Activate all eight regular Arts directly from the D-pad and face buttons, with two diamonds around the Talent Art and native controller prompts.
- Hold **LT + RT / ZL + ZR** for native Talent, Monado and other center-action selection. Timing circles, ally B prompts and quest results retain input priority.
- Compare each party member’s DPS, crit rate, biggest hit and total damage, with results kept after combat.
- See when companions have Break, Topple and Daze Arts ready, including setup and chance-based requirements.
- Update compatible mod logic through a loadable DLL after the initial loader installation, preserving settings and other mod selections.

## 🚀 Getting Started

> Use a package built from this revision for Quick Arts and DLL updates; the published release may be older.

Supports **Monado Next 0.1.7** and **XC1DE NS2 Recomp 0.0.4** on Windows x64, with a completed **Nintendo Switch 2 Edition 2.0.0** setup.

1. Close the game and extract `Xeno-Combat-Tools-*.zip`. [Published downloads](https://github.com/kevinkickback/xeno-dps-meter/releases/latest)
2. Run **Install Xeno Combat Tools.cmd**, choose your recomp, and select the folder containing `xcde.exe` or `xc1de_boot.exe`.
3. Start through your usual launcher. On Monado Next, use the installed profile and enable **Quick Arts**, **Show DPS Meter**, or **Show Combo Arts Cooldowns** under **F1 → Cheats → Xeno Combat Tools**. Recomp enables these features after installation.

Rerun the installer with the game closed to update. Compatible updates replace only the mod DLL and checksum; changed loader interfaces or hook sites need another loader build. Run **Uninstall Xeno Combat Tools.cmd** to remove it. See [installation, settings and troubleshooting](installation.md) for both targets.

## 🎮 Controls

| Meter action | Keyboard | Controller |
|---|---|---|
| Show or hide | **F8** | Tap **L3 + R3** while locked |
| Unlock and move | **F9**, then arrow keys | Hold **L3 + R3**, then D-pad |
| Lock and keep position | **F9** | **B / Cancel** |

The meter remembers its position, hides in menus and detected cutscenes, and keeps tracking when temporarily hidden.

### Quick Arts

On Monado Next, **Quick Arts** is one live toggle for direct controls, native prompts and diamonds. On recomp, `DirectArts=1` and `DiamondArts=1` under `[Controls]` in `xeno-dps.ini` default on; edit with the game closed. [Target settings](installation.md#target-settings)

| Position | Left diamond | Right diamond (Switch / Xbox) |
|---|---|---|
| Left | D-pad Left | Y / X |
| Top | D-pad Up | X / Y |
| Bottom | D-pad Down | B / A |
| Right | D-pad Right | A / B |

Assignments follow the equipped palette's visual order, skipping Talent. Native glyphs follow controller mappings loaded at launch. A press selects and confirms once through the game's existing Art processing. Holding does not repeat; diagonals and simultaneous shortcuts are ignored. Native cooldown, target and range restrictions still apply. Shortcuts become available during Engage's approach, before the first attack.

Hold **LT + RT / ZL + ZR** to focus the center without using it. Use native **Up/Down** to select and **A / Confirm** to activate Talent, Monado or another center action. Stock modifier menus stay closed; direct Arts resume after both triggers are released. Either trigger alone retains native modifier controls. **L/R** target cycling stays native.

Timing circles and quest results release all shortcuts and hide prompts. An actual visible ally interaction prompt releases only **B** (Switch B / Xbox A); nearby allies alone do not. Held buttons must be released after a handoff before they can activate Arts again.

The diamonds also appear with the regular palette during Chain Attacks; use stock Art selection there. **Coverage across all characters, visions and Future Connected is still being tested.** Turn Quick Arts off in Monado, or set both recomp control settings to `0` and relaunch, to restore stock controls and layout.

## 🛠️ Help and development

- [Installation and settings](installation.md): both launchers, feature toggles, INI preferences, updates, removal and troubleshooting.
- [DLL development](dll-mod.md): current architecture, compatibility checks, build/update commands and validation.
- Each published release includes a SHA-256 checksum and GitHub build provenance. Verify with `gh attestation verify <downloaded-zip> --repo kevinkickback/xeno-dps-meter`.

Local prompt textures are decoded with [bcdec](https://github.com/iOrange/bcdec) by Sergii Kudlai, under the MIT license in the bundled header.

## 📄 License

Xeno Combat Tools is an independent add-on. [GPL-3.0-or-later](../LICENSE) · [Monado Next](https://github.com/danekon1/monado-next) · [XC1DE NS2 Recomp](https://github.com/MorpheusCode117/xc1de-ns2-recomp)
