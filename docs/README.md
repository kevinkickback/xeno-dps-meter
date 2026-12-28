![Xeno Combat Tools, with the party damage meter and combo Art cooldowns](images/header.png)

## ✨ Features

- Compare each party member’s DPS, crit rate, biggest hit, and total damage.
- See when companions have Break, Topple, and Daze Arts ready. The cooldown section also flags Arts that need setup or only have a chance to work.
- Review your last fight after combat ends. The meter keeps the enemy’s name with the results.

## 🚀 Getting Started

Supports **Monado Next 0.1.7** and **XC1DE NS2 Recomp 0.0.4** with a completed **Nintendo Switch 2 Edition 2.0.0** setup.

1. Close the game and extract the `Xeno-Combat-Tools-*.zip` from the latest release. [Download](https://github.com/kevinkickback/xeno-dps-meter/releases/latest)
2. Run **Install Xeno Combat Tools.cmd**. Pick your recomp and select the game folder containing `xcde.exe` or `xc1de_boot.exe`.
3. Start the game with your usual launcher. On Monado Next, choose the profile shown by the installer and enable **Show DPS Meter**, **Show Combo Arts Cooldowns**, or both under **F1 → Cheats → Xeno Combat Tools**. On XC1DE NS2 Recomp, both sections are available after installation.

If Monado Next’s launcher is in a separate folder, the installer may also ask for the folder containing `VERSION` and `tools`.

To upgrade, run the new installer with the game closed. For Monado Next, select your existing meter profile in the launcher first so the installer can carry over its saved toggle. Both installers keep the meter’s saved position.

## 🎮 Controls

| Action | Keyboard | Controller |
|---|---|---|
| Show or hide | **F8** | Tap **L3 + R3** together while the meter is locked |
| Unlock and move | **F9**, then the arrow keys | Hold **L3 + R3**, then use the **D-pad** |
| Lock and keep position | **F9** | **B / Cancel** |

### Experimental Quick Arts

In Monado Next, enable **Quick Arts** under **F1 → Cheats**. In XC1DE NS2 Recomp, add `DpadArts=1` under `[Controls]` in `xeno-dps.ini` with the game closed. Quick Arts becomes available as soon as the regular battle palette opens after **Engage**.

- Tap **D-pad Left** or **Right** to move the Art cursor one slot on release. **L** and **R** (**LB** and **RB** on Xbox) cycle targets normally.
- Hold **D-pad Left** or **Right** to see a separate prompt above each Art on that side. Press the displayed button to use the corresponding Art. Releasing a hold without using an Art leaves the cursor in place. Prompts use the controller style and button mappings from the recomp's `controls.ini` at launch.
- The prompts use local game artwork and fall back to text if that artwork is unavailable. Set an explicit controller style in XC1DE NS2 Recomp if its automatic device selection differs from the overlay.
- Use the normal palette controls for the Talent Art. The shortcuts give priority to **ZL**, **ZR**, and D-pad Up and Down, and are limited to the regular combat palette.
- Turn off **Quick Arts** in Monado Next, or set `DpadArts=0` in XC1DE NS2 Recomp with the game closed, to restore stock D-pad behavior.

### Experimental two-diamond Arts palette

To try the two-diamond layout, set `DiamondArts=1` under `[Controls]` in `monado-dps.ini` for Monado Next or `xeno-dps.ini` for XC1DE NS2 Recomp, then launch the game. The eight regular Arts form two diamonds around the Talent Art, including when the regular palette appears during a Chain Attack. Quick Arts prompts follow the new positions during regular combat. Use the game's standard Art selection controls during Chain Attacks. Set `DiamondArts=0` and relaunch to return to the horizontal row.

### Experimental direct diamond controls

This branch adds immediate shortcuts for all eight regular Arts. With the game closed, add this to `xeno-dps.ini` (XC1DE NS2 Recomp) or `monado-dps.ini` (Monado Next):

```ini
[Controls]
DirectArts=1
DiamondArts=1
```

On Monado Next, also enable **Quick Arts** under **F1 → Cheats**. XC1DE enables the shortcuts from `DirectArts=1` alone. Direct mode takes precedence over the D-pad hold shortcuts. It defaults to the diamond layout when `DiamondArts` is omitted; an explicit `DiamondArts=0` keeps the row.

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

Regular Art shortcuts are available in the engaged/approaching phase even when a secondary center action is selected; native target/range/cooldown validation still decides execution. Quest-result popups automatically release all shortcut buttons and hide the overlay/prompts while opening, visible, or closing, then restore direct controls.

Talent/Monado execution and selection use the native palette through the held chord. Chain Attacks, visions, and Future Connected retain the existing implementation's restrictions. Timing circles, visible ally B prompts, and quest-result popups have the input guards described above. **Runtime validation of contextual prompt priority and all characters is still required.** Set `DirectArts=0` and relaunch to return to the existing controls (`DpadArts` determines whether hold shortcuts remain enabled). Set `DiamondArts=0` as well to restore the row.

See [the XC3 comparison and validation notes](direct-arts.md) for the implementation scope and remaining checks.

The meter defaults to the bottom-left corner and remembers where you move it. It hides in menus and detected cutscenes. Temporarily hiding the meter keeps tracking active. When the game’s battle-end signal is unavailable, a long gap between damage events can split an encounter.

## 🛠️ Help

- To remove the overlay, close the game and run **Uninstall Xeno Combat Tools.cmd**. Choose the same recomp and game folder. XC1DE NS2 Recomp rebuilds the stock game with your current cheat selection. Monado Next restores its backed-up executable.
- If the installer reports missing build files or a mismatched runtime, finish or repair the supported setup using its normal launcher.
- If the meter is missing, press **F8** during gameplay to clear a temporary hide. On Monado Next, confirm **Xeno Combat Tools** is checked under **Mods & cheats → Installed packages** in the active profile.
- XC1DE NS2 Recomp keeps the meter linked when its setup rebuilds the game. Reinstall the updated meter if a Monado Next rebuild restores its stock executable. [XC1DE guide](xc1de.md) · [Monado Next guide](monado-next.md)
- Each release includes a SHA-256 checksum and GitHub build provenance. To verify the ZIP with GitHub CLI, run `gh attestation verify <downloaded-zip> --repo kevinkickback/xeno-dps-meter`.

Local prompt textures are decoded with [bcdec](https://github.com/iOrange/bcdec) by Sergii Kudlai, available under the MIT license in the bundled header.

## 📄 License

Xeno Combat Tools is an independent add-on. [GPL-3.0-or-later](../LICENSE) · [Monado Next battle hooks](https://github.com/danekon1/monado-next) · [Xenoblade Data character rows](https://xenobladedata.github.io/xb1de/bdat/bdat_common/BTL_pclist.html)
