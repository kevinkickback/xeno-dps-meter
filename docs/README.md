# Xeno DPS Meter

Xeno DPS Meter shows per-character DPS, critical hit percentage, highest hit, and total damage for the current or last fight.

![Party DPS with sample combat numbers](images/dps-meter.png)

## Install

Supports **Monado Next 0.1.7** and **XC1DE NS2 Recomp 0.0.4** on Windows, with a completed **Xenoblade Chronicles Definitive Edition Switch 2 Edition 2.0.0** setup.

1. Close the game and extract the `Xeno-DPS-Meter-*.zip` from the [latest release](https://github.com/kevinkickback/xeno-dps-meter/releases/latest).
2. Run **Install Party DPS.cmd**, choose your recomp, and select its game folder. Wait for the installer to finish.
3. Open your usual launcher and play. **Monado Next** users select the profile shown by the installer and enable **F1 → Cheats → Show DPS Meter**. **XC1DE NS2 Recomp** users are ready to play.

Choose the folder containing `xcde.exe` for Monado Next or `xc1de_boot.exe` for XC1DE NS2 Recomp. Folder names and drive letters are up to you. If Monado Next’s launcher is separate, the installer may also ask for the folder containing `VERSION` and `tools`.

Each release includes a SHA-256 checksum and GitHub build provenance. With GitHub CLI, run `gh attestation verify <downloaded-zip> --repo kevinkickback/xeno-dps-meter` to verify the ZIP.

## Controls

| Action | Keyboard | Controller |
|---|---|---|
| Show or hide | **F8** | Tap **L3 + R3** together while the meter is locked |
| Unlock and move | **F9**, then the arrow keys | Hold **L3 + R3**, then use the **D-pad** |
| Lock and keep position | **F9** | **B / Cancel** |

The meter hides during game menus and detected cutscenes. Temporary hiding keeps tracking active. Crit % counts positive damage events flagged as critical by the game. Multi-hit Arts can contribute several events. After a battle, the meter keeps the last totals. The fallback can split a fight after a long gap between hits.

**Combo Arts Cooldowns** shows one icon per equipped combo type for each AI companion. When multiple Arts share a type, `1/2 ready` means one is off cooldown and can provide its normal combo effect when the target meets the usual chain requirements. The meter prioritizes a ready, reliable Art, then an available chance-based Art, then the earliest relevant timer. **Chance** marks Riki’s available Roly-Poly and leaves it out of the reliable ready count. **Needs setup** on Starlight Kick and Electric Gutbuster follows the game’s live combo status. Other Art-specific prerequisites, such as Final Cross’s tension requirement, appear as labels when the Art is off cooldown. The AI still chooses when to act. On Monado Next, **F1 → Cheats** has separate **Show DPS Meter** and **Show Combo Arts Cooldowns** toggles. [Art data and in-game descriptions](https://xenobladedata.github.io/xb1de/bdat/bdat_common/pc_arts.html)

The DPS header follows the enemy named in the game's target HUD during combat and keeps the last name with the fight summary.

## XC1DE NS2 Recomp

The [XC1DE NS2 Recomp adapter](xc1de.md) keeps the meter available after a rebuild through the installation’s setup pipeline.

## Uninstall or troubleshoot

- To remove the meter, close the game and run **Uninstall Party DPS.cmd**. Choose the same recomp and game folder. XC1DE NS2 Recomp rebuilds the stock game with your current cheat selection. Monado Next restores its backed-up executable.
- If the installer reports missing build files or a mismatched runtime, finish or repair the supported setup using its normal launcher.
- If the F1 setting is enabled and the meter is missing, check `monado-dps-status.tsv` in the game folder. Confirm **Xeno Combat Tools** is checked under **Mods & cheats → Installed packages** in the profile you launched. Press **F8** during gameplay to clear a temporary hide.

Party DPS is an independent add-on distributed under [GPL-3.0-or-later](../LICENSE). It uses battle hooks documented in [Monado Next](https://github.com/danekon1/monado-next) and character rows documented by [Xenoblade Data](https://xenobladedata.github.io/xb1de/bdat/bdat_common/BTL_pclist.html). See the [maintainer proposal](https://github.com/kevinkickback/xeno-dps-meter/blob/main/docs/upstream-proposal.md) for the implementation details and acceptance tests.
