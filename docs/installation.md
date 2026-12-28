# Installation and settings

Supports **Monado Next 0.1.7** and **XC1DE NS2 Recomp 0.0.4** on Windows x64 with a completed **Switch 2 Edition 2.0.0** setup.

## Install, update and remove

1. Close the game and extract the Xeno Combat Tools package.
2. Run **Install Xeno Combat Tools.cmd**, choose your recomp, and select the folder containing `xcde.exe` or `xc1de_boot.exe`. Monado Next may also need its launcher folder containing `VERSION` and `tools`.
3. Use your usual launcher to play. Installation does not start the game.

The first install builds a small loader into the executable. Compatible updates replace only `xeno-combat-tools.dll` and its checksum; changed hook sites or loader interfaces require another loader build. Always close and restart the game when updating. See [DLL development](dll-mod.md) for build details.

Rerun the installer to upgrade. Recognized older installations are backed up and restored before the loader is applied. Cleanup is limited to verified files belonging to this mod; unknown changes stop the operation. Other mod folders, saves and profile selections are preserved.

Fresh recomp installs create their own backup. If an existing install's setup backup is missing, install and uninstall can recover it by reversing the mod's exact known changes and checking the recovered stock script. Unknown edits require repairing the setup files through the normal launcher.

Run **Uninstall Xeno Combat Tools.cmd** with the game closed to remove the integration. Monado Next restores its verified original executable; recomp restores its setup script and rebuilds stock using the current cheat selections. Rollback backups are retained in `monado-data/party-dps` or `work/xeno-dps-xc1de-backup` and `work/xeno-dll-transition`.

## Target settings

| | Monado Next | XC1DE NS2 Recomp |
|---|---|---|
| Enable features | **F1 → Cheats → Xeno Combat Tools** | INI settings below; meter sections enabled after install |
| Quick Arts | One live toggle bundles direct controls, native prompts and diamonds | `DirectArts=1` and `DiamondArts=1` under `[Controls]` |
| Settings file, beside the EXE | `monado-dps.ini` | `xeno-dps.ini` |
| Status log, beside the EXE | `monado-dps-status.tsv` | `xeno-dps-status.tsv` |
| After a game rebuild | Rerun the installer if the loader is replaced | The setup integration keeps the loader installed |

On Monado Next, select your existing custom profile before upgrading. Keep **Xeno Combat Tools** checked under **Mods & cheats → Installed packages**. If the active profile is **Vanilla**, installation creates a **DPS Meter** profile. Fresh installs start with F1 feature toggles off. **Quick Arts**, **Show DPS Meter**, and **Show Combo Arts Cooldowns** are independent; Quick Arts itself is a packed layout/control toggle. Monado ignores the recomp-only INI control overrides.

On recomp, direct controls and diamonds default on. Edit these settings with the game closed and relaunch:

```ini
[Controls]
DirectArts=1
DiamondArts=1
```

Set both to `0` to restore stock controls and the horizontal row. `DiamondArts=0` alone keeps direct controls with the row.

## Meter preferences and troubleshooting

The [README](README.md#-controls) lists keyboard and controller controls. Both targets remember the panel position. Their INI files also support `Theme=native` or `Theme=compact`, `Opacity` from 100 to 255, and `HideDuringEvents=0` to keep the panel visible in detected events. Set `X=-2` and `Y=-1` to reset its position to the lower-left corner.

If the meter is missing, try **F8** and check Monado's active package and F1 toggles. `xeno-loader-status.tsv` reports missing DLLs, checksum failures or API incompatibility; these leave stock behavior active. Repair missing build files or a mismatched runtime through the normal launcher before reinstalling. Updated game or launcher versions need a compatibility check.

The meter counts finalized direct and linked damage events, including possible overkill. Multi-hit Arts can contribute multiple events; misses and zero damage are excluded. Native battle results close the fight when available. A 4.5-second gap without tracked damage is the fallback and can split an encounter. Hiding the panel does not stop tracking.
