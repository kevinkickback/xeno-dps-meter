![Xeno Combat Tools: Quick Arts diamond palette, party damage meter and companion Art cooldowns](images/header.png)

## ✨ Features

- Activate all eight regular Arts directly from the D-pad and face buttons, with a two-diamond palette around the Talent Art.
- See native controller prompts beside each Art. Hold **LT + RT / ZL + ZR** to use the game's center-action selection for Talent, Monado and other commands.
- Compare each party member’s DPS, crit rate, biggest hit, and total damage.
- See when companions have Break, Topple, and Daze Arts ready. The cooldown section also flags Arts that need setup or only have a chance to work.
- Review your last fight after combat ends. The meter keeps the enemy’s name with the results.
- Update compatible mod logic through a loadable DLL after the one-time loader installation. The installer preserves settings and other mod selections.

## 🚀 Getting Started

> Quick Arts and DLL updates are part of the current source build. Use a package built from this revision; the published release may be older.

Supports **Monado Next 0.1.7** and **XC1DE NS2 Recomp 0.0.4** with a completed **Nintendo Switch 2 Edition 2.0.0** setup.

1. Close the game and extract the matching `Xeno-Combat-Tools-*.zip` source/release package. [Published downloads](https://github.com/kevinkickback/xeno-dps-meter/releases/latest)
2. Run **Install Xeno Combat Tools.cmd**. Pick your recomp and select the game folder containing `xcde.exe` or `xc1de_boot.exe`.
3. Start the game with your usual launcher. On Monado Next, choose the profile shown by the installer and enable **Quick Arts**, **Show DPS Meter**, **Show Combo Arts Cooldowns**, or any combination under **F1 → Cheats → Xeno Combat Tools**. On XC1DE NS2 Recomp, Quick Arts and both meter sections are available after installation.

If Monado Next’s launcher is in a separate folder, the installer may also ask for the folder containing `VERSION` and `tools`.

To upgrade, run the new installer with the game closed. For Monado Next, select your existing meter profile in the launcher first so the installer can carry over its saved toggle. Both installers keep the meter’s saved position. A recognized older linked installation is backed up and restored before the DLL loader is applied. Later compatible updates replace the mod DLL and its checksum without relinking the game; changed hook sites or loader interfaces require another relink. See [DLL updates and migration](dll-mod.md).

## 🎮 Controls

| Action | Keyboard | Controller |
|---|---|---|
| Show or hide | **F8** | Tap **L3 + R3** together while the meter is locked |
| Unlock and move | **F9**, then the arrow keys | Hold **L3 + R3**, then use the **D-pad** |
| Lock and keep position | **F9** | **B / Cancel** |

### Quick Arts: two-diamond palette

On Monado Next, **F1 → Cheats → Xeno Combat Tools → Quick Arts** enables the diamond layout and direct controls together. Turning it off restores the stock row, input and prompts during gameplay. On XC1DE NS2 Recomp, set `DiamondArts=1` under `[Controls]` in `xeno-dps.ini` to enable the layout. The eight regular Arts form two diamonds around the Talent Art, including when the regular palette appears during a Chain Attack. Quick Arts prompts follow the new positions during regular combat. Use the game's standard Art selection controls during Chain Attacks. On recomp, set `DiamondArts=0` and relaunch to return to the horizontal row.

### Quick Arts: direct controls

Quick Arts provides immediate shortcuts for all eight regular Arts. On Monado Next, enable **Quick Arts** under **F1 → Cheats → Xeno Combat Tools**. That single toggle controls the diamond layout, mapped prompts and direct input together; no INI control settings are needed.

For XC1DE NS2 Recomp, these settings are available in `xeno-dps.ini` with the game closed:

```ini
[Controls]
DirectArts=1
DiamondArts=1
```

XC1DE enables the shortcuts from `DirectArts=1` alone. Direct controls are the only shortcut mode on this branch and default on. The diamond layout also defaults on when `DiamondArts` is omitted; an explicit `DiamondArts=0` keeps the row.

| Position in diamond | Left diamond | Right diamond (Switch / Xbox) |
|---|---|---|
| Left | D-pad Left | Y / X |
| Top | D-pad Up | X / Y |
| Bottom | D-pad Down | B / A |
| Right | D-pad Right | A / B |

Assignments follow the equipped palette's visual order, skipping the central Talent Art. Both diamonds show their button prompts during regular combat. Prompts follow the controller mappings read from `controls.ini` at launch; Face and D-pad prompts use local native button artwork when available, with tighter, slightly overlapping placement above the Art icons. Recomp reads its prompt style from nxrt.ini; controls.ini continues to supply button remapping.

Timing circles temporarily release all shortcut buttons and hide prompts. A live, visible native B interaction prompt releases only B (Switch B / Xbox A); the other seven shortcuts remain available, including D-pad Down. The B shortcut glyph hides while reserved. Nearby allies and help-message timers alone do not reserve B. A button held across a prompt ending must be released before it can activate an Art.

A press selects its slot and submits one confirm through XC1's existing palette processing. Holding a button does not repeat it. Empty and system-command slots are ignored. D-pad diagonals and simultaneous shortcut buttons are ignored; release them before trying again.

Hold **LT+RT / ZL+ZR** during regular combat to focus the central Talent Art without activating it and temporarily use stock palette controls. While held, use **Up/Down** to select a center action and **A** to confirm, using your stock controller mapping. The chord takes ownership even after LT locks the palette for its camera menu or RT opens party commands, and masks the triggers so stock modifier menus stay closed. It remains a stock-control bypass until both triggers are released; held action buttons must be released before becoming direct Arts again. Either trigger alone retains the previous stock-control bypass behavior. Target cycling with **L/R** stays native.

Regular Art shortcuts become available when native Engage sets the player battle-focus flag, including the approach before the first attack and while a secondary center action is selected; native target/range/cooldown validation still decides execution. Quest-result popups automatically release all shortcut buttons and hide the overlay/prompts while opening, visible, or closing, then restore direct controls.

Talent/Monado execution and selection use the native palette through the held chord. Chain Attacks, visions, and Future Connected retain the existing implementation's restrictions. Timing circles, visible ally B prompts, and quest-result popups have the input guards described above. **Gameplay coverage across all characters and special battle states is still being tested.** On Monado Next, turn off **Quick Arts** to restore stock controls and layout together. On recomp, set `DirectArts=0` and relaunch to restore stock input; set `DiamondArts=0` as well to restore the row.

See [the XC3 comparison and validation notes](direct-arts.md) for the implementation scope and remaining checks.

The meter defaults to the bottom-left corner and remembers where you move it. It hides in menus and detected cutscenes. Temporarily hiding the meter keeps tracking active. When the game’s battle-end signal is unavailable, a long gap between damage events can split an encounter.

## 🛠️ Help

- To remove the overlay, close the game and run **Uninstall Xeno Combat Tools.cmd**. Choose the same recomp and game folder. XC1DE NS2 Recomp rebuilds the stock game with your current cheat selection. Monado Next restores its backed-up executable.
- If the installer reports missing build files or a mismatched runtime, finish or repair the supported setup using its normal launcher.
- If the meter is missing, press **F8** during gameplay to clear a temporary hide. On Monado Next, confirm **Xeno Combat Tools** is checked under **Mods & cheats → Installed packages** in the active profile.
- XC1DE NS2 Recomp keeps the meter linked when its setup rebuilds the game. Reinstall the updated meter if a Monado Next rebuild restores its stock executable. [XC1DE guide](xc1de.md) · [Monado Next guide](monado-next.md)
- The mod DLL is loaded at game startup. Close the game before updating; live unloading/reloading is not supported. If it cannot pass its checksum/API checks, the loader keeps stock controls and writes `xeno-loader-status.tsv`.
- These supported packages target **Windows x64**. Native Linux builds are not provided by this project.
- Each release includes a SHA-256 checksum and GitHub build provenance. To verify the ZIP with GitHub CLI, run `gh attestation verify <downloaded-zip> --repo kevinkickback/xeno-dps-meter`.

Local prompt textures are decoded with [bcdec](https://github.com/iOrange/bcdec) by Sergii Kudlai, available under the MIT license in the bundled header.

## 📄 License

Xeno Combat Tools is an independent add-on. [GPL-3.0-or-later](../LICENSE) · [Monado Next battle hooks](https://github.com/danekon1/monado-next) · [Xenoblade Data character rows](https://xenobladedata.github.io/xb1de/bdat/bdat_common/BTL_pclist.html)
