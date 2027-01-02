# DLL development

Both targets use the same architecture: a small executable loader forwards stock runtime handlers first, then dispatches to `xeno-combat-tools.dll`. The payload contains the combat tools and hook registry. The supplied runtime DLLs remain unchanged. This is the mod's own compatibility layer, not a documented upstream plugin format.

## Build and update

Release installers verify and copy target-specific prebuilt DLLs. They use the completed game's Python, nxrecomp and Zig tools only for integration and the first-time loader build. Source checkouts without packaged payloads retain the development DLL build path. After the initial loader build, payload logic changes need only a DLL update:

- Recomp: `installer/xc1de/deploy.py --install <game-folder> --update-mod-only`
- Monado Next: `installer/monado-next/Install Monado Combat Tools.ps1 -InstallDirectory <game-folder> -PackageDirectory <launcher-folder> -UpdateModOnly`

The explicit update-only options refuse an incompatible loader instead of relinking it. Restart after updating; live unloading/reloading is not supported. [Installation and settings](installation.md) covers profiles, migration and removal.

Release maintainers build both payloads with no game install or assets:

```text
python tools/build_release.py --zig <zig-executable> --version <version>
python tools/check_prebuilt.py
python tools/package.py --version <version>
```

The builder uses the vendored open-source nxrecomp headers, builds Windows x64 DLLs and checks both query interfaces on Windows. Packaging refuses stale source fingerprints, mismatched versions and invalid DLLs. CI pins the compiler version/setup action, verifies its upstream signature through mirror-aware setup, builds on Windows and retains ZIP checksum/provenance. The installer validates each manifest against the selected target, the local context header, loader/hook contract, exports and DLL checksum. These are integrity/compatibility checks, not a publisher signature.

The ZIP root contains the two CMD files, README.md and installer/. Minimal loader code lives in installer/runtime/ because fresh installations must still relink the game-side hooks; the payload implementation is absent. Corresponding source remains available in the tagged GitHub Source code download. Licenses/notices are under installer/licenses/.

## Source layout

| Files | Responsibility |
|---|---|
| `src/xeno_dps.cpp` | Direct Arts, diamond layout, native glyphs, contextual input guards, damage and cooldown UI |
| `src/xeno_payload.cpp`, `src/xeno_hooks.h` | DLL entry point and registered game callbacks |
| `src/xeno_loader.cpp`, `src/xeno_mod_api.h` | Stock-first dispatch and versioned C ABI |
| `src/xeno_hook_sites.def`, `src/xeno_hook_words.json`, `src/xeno_dps_signatures.py` | Target hook sites and compatibility guards |
| `src/xeno_hook_build.py`, `src/xeno_dll.py`, `src/xeno_dll_build.py` | Isolated lift, loader contract/prebuilt validation and development DLL build |
| `installer/` | Target-specific launcher integration, ownership records and rollback |

The build helper merges 53 declared sites per target (34 original sites plus 19 supplemental-damage/lifecycle sites) into nxrecomp's standard callouts in an isolated lift. It checks instruction signatures, lifter inputs and cached outputs, and recompiles affected objects. It does not insert mod statements into generated game C++. A filtered import library keeps the runtime's DATA imports while resolving the three dispatchers inside the executable.

The versioned C API validates the target, context layout and hook contract; no C++ containers or allocation ownership cross the boundary. Stock handled entry/mid hooks stop the chain. Recomp observes finalized damage at `main+0x4FE47C` / `0x4FC8C4`; Monado uses `0x4FE470` / `0x4FC8A4`, after built-in cheat handlers.

ABI v1 retains the numeric `siteCount` preflight value of 34 on both host and
payload. It is not a dispatch-array length. The `siteContract` digest identifies
and validates the complete current 53-site manifest; incompatible older
manifests are rejected by that digest. Changing the numeric value alone would
break existing otherwise-matching v1 hosts, so it remains part of the v1 handshake.

The DLL exports only `XenoCombatQueryV1`. The loader uses an explicit path beside the executable, restricted dependency search, an installer-written SHA-256 pin, and mapped API/function checks. It keeps the DLL loaded until exit. The pin catches corruption or an unrecorded replacement; it is not a signature or sandbox. Missing or incompatible payloads retain stock behavior. No injection, service, autostart entry or antivirus exclusion is installed. Unsigned builds can still receive antivirus or SmartScreen warnings.

The `legacy_native_link.txt` and `legacy_owned.json` installer data exist only to recognize and safely remove old installations. They do not provide an executable-linked build mode.

## Gameplay integration

Quick Arts selects the equipped visual slot and submits one native confirm; the game retains target, range, cooldown, queue, damage and animation validation. Native Art clips form the diamonds. The current native D-pad cells Left/Up/Down/Right are **24/22/23/25**. No XC3 battle code or assets are transplanted.

Engage's native battle-focus flag permits direct input during approach before attack range. Both triggers focus the center without confirming and suppress modifier menus until both are released. Timing circles and quest results hand off all buttons; only an actual visible ally interaction prompt reserves B. Held buttons must be released before they can cast again.

Keyboard shortcuts use F2, Shift+F2 and Ctrl+F2. The audit checked the [recomp boot controls](https://github.com/MorpheusCode117/xc1de-ns2-recomp/blob/main/xc1de/src/xc1de_boot.cpp), the [shared Monado boot layer](https://github.com/Duck912/xcde-ns2-recomp/blob/main/xc2/src/xc2_boot.cpp), native overlay bindings and both installed `controls.ini`/`nxrt.ini` files. F1 is settings, F10 FPS, F11 fullscreen and F12 screenshots; F9 traces frames. Recomp additionally uses F3/F4 for navigation, F5 for voice, and F6–F8 for optional voice diagnostics. Its LT/ZL+R3 picker and Minus+Plus settings chord are distinct from our Select-then-R3 gesture. User-remapped F2/native overlay conflicts disable the affected shortcut rather than overriding it.

The local `QuickArts` preference is polled and persisted independently of Monado's F1 master permission. The runtime does not export its cached cheat-toggle API, so shortcuts do not rewrite the F1 checkbox. Field observation and shortcut polling remain active while all effective features are off, allowing a paused Quick Arts feature to be resumed. Context handoffs cancel pending modifier gestures; a Select-only tap is replayed on release, with duplicate native samples returning the same pulse.

## Validation

Run with the bundled Python against a completed recomp installation:

```text
python tools/check_controls.py --install <recomp-folder>
python tools/check_dll.py --install <recomp-folder>
python tools/check_dll_installer.py --install <recomp-folder>
python tools/check_installer_files.py
powershell -NoProfile -ExecutionPolicy Bypass -File tools/check_installer_ui.ps1
python tools/build_release.py --zig <zig-executable> --version <version>
python tools/check_prebuilt.py
python tools/package.py --version <version>
```

The checks cover input/context guards, layout, damage, actual glyphs, payload registries for both targets, instruction/import contracts, stock-first loader dispatch, ABI and checksum rejection, DLL replacement with an unchanged host, and scoped migration/rollback. See [testing and PR checks](testing.md) for the asset-free CI gate and local test selection. Game code and native assets stay local. Only the mod DLLs are released; this Win32 UI and the supported packages target Windows x64. Building release DLLs does not require game code or assets.

Gameplay acceptance remains necessary: all eight Arts, both trigger orders and center selection, engage outside attack range, timing circles, visible ally B interactions, quest results, Monado's F1 toggle, remapped controls, Chain Attacks, visions, all characters and Future Connected. Check Select-only taps, Select-then-R3 toggles, native Minus+Plus menus, and focus/menu transitions while Select is held. Automated tests do not establish complete gameplay compatibility.

Compatible recomp updates track the loader ABI and hook contract independently of Python helper changes. Verified older four-part fingerprint records remain compatible when the loader contract and executable hash match. DLL-only updates retain rollback copies of mod files without duplicating the large unchanged game executable.

Monado prompt vectors are rendered into the DLL at build time from its GPL prompt painter (`src/third_party/monado`); there are no additional installed glyph files. Badge style/mapping changes are checked during play.

Control-test glyph extraction runs in a short-lived subprocess so the runtime and its media dependencies are released before compilation and test execution continue.

Recomp installer builds retain their local hook compiler cache under `obj/recomp` beside the extracted installer, matching Monado's cache lifetime. Release DLLs are prebuilt; developer DLL caches also live here in source checkouts. Cached hook objects are checked against source, generated and runtime headers, compiler, flags, and object hashes. Removal cleans the game directory without deleting this rebuildable source-side cache. Normal launcher rebuilds without the installer use the existing game-local cache.

The shared keyboard/mouse painter is a C++ adaptation of Monado's native keycap and mouse vectors, checked pixel-for-pixel against the vendored painter, including the corrected C/G stroke paths. It renders arbitrary remapped labels during play without an external process. Controller badge checks compare the visible face and D-pad bounds at 720p and 1440p.

Release versions come from `VERSION`; build/package arguments and release tags must match it. Both pull requests and pushes to main run the same Windows build/check workflow used by tagged releases. Release ZIPs are uploaded only after those checks pass.

For local lint checks, install `.github/requirements-lint.txt` in a development environment, install actionlint 1.7.12, and run `powershell -NoProfile -File tools/lint.ps1`. Ruff checks Python correctness without formatting rules; actionlint validates GitHub workflows, and the Windows PowerShell parser checks installer/test scripts. Vendored code is excluded from Python lint. These are developer tools, not mod installer prerequisites.
