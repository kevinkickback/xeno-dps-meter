# Loadable mod DLL

Both supported Windows x64 targets load `xeno-combat-tools.dll` beside the game executable. The checksum is stored in `xeno-combat-tools.dll.sha256`. The mod starts through a small host loader installed once; the supplied runtime DLL stays unchanged.

## Install and update

Close the game and run **Install Xeno Combat Tools.cmd** as usual. The installer identifies the target and handles the transition automatically. A compatible installed loader means only the mod DLL and its checksum are updated; the game executable is not relinked. New hook locations or a changed host interface require one more loader build.

For an explicitly DLL-only update, use `--update-mod-only` with the recomp Python installer or `-UpdateModOnly` with the Monado Next PowerShell installer. These options fail rather than rebuilding an incompatible loader. Source builds use the tools already installed with each supported recomp.

Restart the game after updating. The first implementation intentionally does not unload or replace a live module: UI workers and callbacks must remain valid until process exit. If the DLL is missing, fails its checksum or has an incompatible API, the loader retains stock behavior and records its state in `xeno-loader-status.tsv`.

## Older installations and other mods

Supported older linked versions are recognized using exact setup templates, executable markers and owned-file hashes. The installer snapshots its integration, restores the old linked version before applying the DLL loader, and restores the snapshot if the upgrade fails.

Recomp rebuilds stock integration using the current other-mod/cheat selections. Monado restores the original executable already verified in its mod record. Neither migration removes unrelated mod folders, saves, runtime DLLs or global settings. Existing profile selections are preserved. Unknown executable/setup/source edits or an unrecorded DLL/checksum occupying our filenames stop the operation rather than being overwritten. Cleanup uses explicit owned filenames; it does not search for similarly named mod folders and delete them.

Modern installs record the DLL and installed support-file hashes. Compatible updates validate those records before replacing files. Uninstall restores the appropriate stock integration and removes only recognized mod files. Backups remain available under each target's existing mod state/transition directories.

## Loader interface

`src/xeno_mod_api.h` defines a versioned C ABI. The host passes a guest-call service, target, context ABI/size and hook contract. The DLL exports only `XenoCombatQueryV1` and returns its startup/dispatch table. No C++ containers or ownership of allocated memory cross this boundary.

The loader forwards stock handlers first, validates the returned table and executable callbacks against the loaded module, copies the accepted table and keeps the DLL loaded. It loads one explicit file beside the executable with a restricted dependency search. Standard Windows BCrypt supplies SHA-256; no custom cryptography, process injection, service, autostart entry or antivirus exclusion is installed.

DLLs still execute trusted native code. The checksum helps detect corruption or an unrecorded replacement; someone able to replace both the DLL and checksum can bypass that integrity pin. It is not a signature or sandbox. Use the locally built package or a trusted distribution. Unsigned builds can still receive antivirus or SmartScreen warnings; a clean local scan is not a universal guarantee.

## Verification and platforms

`tools/check_dll.py` tests missing/bad modules, checksum rejection before loading, invalid API pointers/callbacks, ABI mismatches, stock-first dispatch and restart-only lifetime. It replaces two fixture DLLs while verifying the host executable remains byte-identical, and queries both production payloads without starting the game. `tools/check_dll_installer.py` tests scoped legacy cleanup, failure rollback, preservation of unrelated files/settings and refusal of unknown edits. Existing control, damage and glyph checks remain in `tools/check_controls.py`.

The release workflow packages source on an Ubuntu runner; that is not a native Linux game build.

The supported Monado Next 0.1.7 and XC1DE NS2 Recomp 0.0.4 packages target Windows x64. This DLL/Win32 overlay does not provide a native Linux port. Wine/Proton compatibility is separate from native support and is not established by these tests. The upstream projects do not currently document an external native-plugin format; this is Xeno Combat Tools' own compatibility layer.
