# Xeno Combat Tools for XC1DE NS2 Recomp

This adapter targets MorpheusCode117’s **XC1DE NS2 Recomp 0.0.4** Windows package and the checked **Switch 2 Edition 2.0.0** game build. It uses the normal launcher and gives the meter its own `xeno-dps.ini` for position and display preferences.

- **F8** shows or hides the meter. **F9** unlocks arrow-key movement or locks the position.
- **Tap L3 + R3** together while locked to show or hide it. **Hold L3 + R3** to unlock D-pad movement, then press **B / Cancel** to lock it.
- The meter becomes available when the game reaches the field. The installation’s setup pipeline keeps the meter linked when it rebuilds the game executable. The F1 menu setting is specific to Monado Next.

## Local deployment

With the game closed, run **Install Xeno Combat Tools.cmd**, choose **XC1DE NS2 Recomp**, and select its game folder. The installer runs an offline rebuild and saves the original setup script, boot executable, and build manifest under `work/xeno-dps-xc1de-backup` in the installation.

For an offline rebuild that skips game and shader startup, run the following from the game folder:

```powershell
& .\app\tools\python\python.exe -u -B app\engine\xc1de_setup.py --repo app --install . --exefs exefs --skip ingest,shaders,done
```

The adapter verifies the base and active patched ExeFS instructions, merges declarative hook sites into an isolated nxrecomp lift, then recompiles affected objects and links the native hook bridge against the existing runtime. Generated game C++ receives only the lifter's standard callouts. The stock runtime's handlers run before the mod's registered callbacks. The adapter checks that the package runtime matches the installed DLL and leaves the installed DLL in place. It reads finalized damage after the verified party-damage cheat routines. A patch that changes a guarded instruction in an unrecognized way stops the rebuild with the conflicting offset. See [native hook integration](native-hooks.md).

To remove the meter, run **Uninstall Xeno Combat Tools.cmd**. It restores the original setup script and rebuilds the stock executable from the current cheat selection while preserving the existing runtime DLL.
