# Xeno DPS Meter

Xeno DPS Meter is a Windows overlay for Xenoblade Chronicles: Definitive Edition. It shows each party member’s damage and tracks the AI companions’ Break, Topple, and Daze cooldowns.

![The DPS meter with sample fight data for Shulk, Melia, and Reyn and combo readiness for Shulk and Melia](images/dps-meter.png)

## Install

Supports **Monado Next 0.1.7** and **XC1DE NS2 Recomp 0.0.4** with a completed **Nintendo Switch 2 Edition 2.0.0** setup.

1. Close the game and extract the `Xeno-DPS-Meter-*.zip` from the latest release. [Download](https://github.com/kevinkickback/xeno-dps-meter/releases/latest)
2. Run **Install Party DPS.cmd**. Pick your recomp and select the game folder containing `xcde.exe` or `xc1de_boot.exe`.
3. Start the game with your usual launcher. On Monado Next, choose the profile shown by the installer and enable **Show DPS Meter**, **Show Combo Arts Cooldowns**, or both under **F1 → Cheats → Xeno Combat Tools**. On XC1DE NS2 Recomp, both sections are available after installation.

Custom folder names and drive letters work. If Monado Next’s launcher is in a separate folder, the installer may also ask for the folder containing `VERSION` and `tools`.

To upgrade, run the new installer with the game closed. For Monado Next, select your existing meter profile in the launcher first so the installer can carry over its saved toggle. Both installers keep the meter’s saved position.

## What the meter shows

- **DPS, Crit %, Highest, and Total** for each party member. The header follows the game’s selected enemy and keeps its name on the last-fight summary. Crit % counts damage events, so a multi-hit Art can contribute several events.
- **One cooldown icon per combo type** for each AI companion. A badge such as **1/2 ready** only appears when multiple equipped Arts share that type. Chance-based Arts only contribute to the equipped total.
- **Needs setup** follows the game’s live setup window for Starlight Kick and Electric Gutbuster. **Chance** flags Roly-Poly when it comes off cooldown. Standard chain requirements still apply, and the AI chooses when to use each Art. [Art data and in-game descriptions](https://xenobladedata.github.io/xb1de/bdat/bdat_common/pc_arts.html)

## Controls

| Action | Keyboard | Controller |
|---|---|---|
| Show or hide | **F8** | Tap **L3 + R3** together while the meter is locked |
| Unlock and move | **F9**, then the arrow keys | Hold **L3 + R3**, then use the **D-pad** |
| Lock and keep position | **F9** | **B / Cancel** |

The meter defaults to the bottom-left corner and remembers where you move it. It hides in menus and detected cutscenes. Temporarily hiding the meter keeps tracking active. When the game’s battle-end signal is unavailable, a long gap between damage events can split an encounter.

## Uninstall or troubleshoot

- To remove the meter, close the game and run **Uninstall Party DPS.cmd**. Choose the same recomp and game folder. XC1DE NS2 Recomp rebuilds the stock game with your current cheat selection. Monado Next restores its backed-up executable.
- If the installer reports missing build files or a mismatched runtime, finish or repair the supported setup using its normal launcher.
- If the meter is missing, press **F8** during gameplay to clear a temporary hide. On Monado Next, confirm **Xeno Combat Tools** is checked under **Mods & cheats → Installed packages** in the active profile.
- XC1DE NS2 Recomp keeps the meter linked when its setup rebuilds the game. Reinstall the updated meter if a Monado Next rebuild restores its stock executable. [XC1DE guide](xc1de.md) · [Monado Next guide](monado-next.md)

## Release verification

Each release includes a SHA-256 checksum and GitHub build provenance. To verify the ZIP with GitHub CLI, run `gh attestation verify <downloaded-zip> --repo kevinkickback/xeno-dps-meter`.

Xeno DPS Meter is an independent add-on. [GPL-3.0-or-later](../LICENSE) · [Monado Next battle hooks](https://github.com/danekon1/monado-next) · [Xenoblade Data character rows](https://xenobladedata.github.io/xb1de/bdat/bdat_common/BTL_pclist.html)
