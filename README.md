# Xeno DPS Meter

Xeno DPS Meter adds a small display beside the minimap with per-character DPS, critical hit percentage, highest hit, and total damage for the current or last fight. Monado Next is the currently supported recomp. Support for other recomps is a future goal.

![Party DPS with sample combat numbers](DPS%20All%20Stats%20Preview.png)

## Install

Requires the compatible **Monado Next 0.1.7 Windows build**, a completed **Xenoblade Chronicles Definitive Edition Switch 2 Edition 2.0.0** setup, and the launcher’s existing local build files and toolchain. The installer checks the exact game build, runtime, and launcher hook configuration before installing. The public Monado Next 0.1.6 release falls outside this package’s compatibility range.

1. Close the game and extract the entire ZIP to a writable folder.
2. Double-click **Install Party DPS.cmd**. It uses the game folder and profile saved by Monado Next. If asked, select the game folder containing `xcde.exe` or the launcher folder containing `VERSION` and `tools`. Keep the console open until it reports success.
3. Open the normal **Monado Next** launcher and select the profile named by the installer. If you were using **Vanilla**, select **DPS Meter** under **Mods & cheats**.
4. Click **Play game**, then open **F1 → Cheats → Show Party DPS**. On a gamepad, Monado Next’s default shortcut for opening F1 is **Minus + Plus**.

The installer builds the meter on your PC using the generated game files from your existing setup. It backs up and replaces `xcde.exe` and updates the launcher’s matching hook marker. It uses the regular launcher, profile, and saves. The ZIP contains the add-on source and tools, with no game dump, game executable, or runtime DLL.

## Controls

| Action | Keyboard | Controller |
|---|---|---|
| Show or hide | **F8** | Tap **L3 + R3** together while the meter is locked |
| Unlock and move | **F9**, then the arrow keys | Hold **L3 + R3**, then use the **D-pad** |
| Lock and keep position | **F9** | **B / Cancel** |

The meter hides during game menus and detected cutscenes. Use **Show Party DPS** in F1 to turn tracking off. Temporary hiding keeps tracking active. Crit % counts positive damage events flagged as critical by the game. Multi-hit Arts can contribute several events. After a battle, the meter keeps the last totals. The fallback can split a fight after a long gap between hits.

## XC1DE NS2 Recomp

This branch also has a separate [XC1DE NS2 Recomp 0.0.4 adapter](xc1de/README.md). It uses that recomp’s existing launcher and rebuild process.

## Uninstall or troubleshoot

- Close the game and run **Uninstall Party DPS.cmd** to restore the backed-up executable and hook marker. Backups are under `monado-data/party-dps` in the game folder. Keep this extracted ZIP for uninstalling.
- If your game and launcher are in separate folders, the installer may ask for both. For explicit paths or a custom profile, run `Install Monado DPS.ps1` with `-InstallDirectory`, `-PackageDirectory`, or `-Profile` from PowerShell. Use `-Uninstall` with the same paths to restore the stock executable.
- If the installer reports missing build files, a mismatched runtime, or an unexpected launcher hook marker, finish or repair the matching Monado Next setup in the launcher first. A game or launcher update may require a newer compatible Party DPS release.
- If the F1 setting is enabled and the meter is missing, check `monado-dps-status.tsv` in the game folder. Confirm **Party DPS** is checked under **Mods & cheats → Installed packages** in the profile you launched. Press **F8** during gameplay to clear a temporary hide.

Party DPS is an independent add-on distributed under [GPL-3.0-or-later](LICENSE). It uses battle hooks documented in [Monado Next](https://github.com/danekon1/monado-next) and character rows documented by [Xenoblade Data](https://xenobladedata.github.io/xb1de/bdat/bdat_common/BTL_pclist.html). See the [maintainer proposal](UPSTREAM_PROPOSAL.md) for the implementation details and acceptance tests.
