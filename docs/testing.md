# Testing and PR checks

Use Windows x64, Python and Zig 0.17.1. The completed supported game installs
provide tools for local checks; hosted CI uses vendored headers and no game data.

## Choose checks from the changed behavior

Establish the expected result from the production contract before writing a
test. Search existing suites first. Use representative inputs for an equivalent
path; another case must expose a distinct branch, supported boundary or failure.
Exercise production behavior and mock only external dependencies. Assertions
that repeat fixture values or the implementation's calculation are insufficient.
Use named cases and existing narrow fixture helpers rather than copied bodies.

| Boundary | Checks |
| --- | --- |
| Damage, timing, lifecycle, input or layout | `check_core.py`, then affected game-dependent control checks |
| Native hook sites or ABI | Both DLL queries plus `check_hook_build.py` and `check_dot_hooks.py` against supported local installs |
| Glyphs and rendering | `check_controls.py` with local game assets; inspect relevant offscreen previews and gameplay |
| Installer ownership, migration or removal | Installer file, DLL-installer, UI, Monado label/uninstall and external-host fixtures |
| Package or release | Build both payloads, `check_prebuilt.py`, package ZIP integrity and checksum |
| Documentation | Review exact content, references, supported claims and public/private scope |

`check_core.py` compiles the existing production-subject regressions with
assertions enabled: window selection, layout, ordinary DPS/input, Recomp
callbacks, both targets' DoT attribution/serialization and hook registries. It
runs in an isolated fixture directory without a game installation or assets.

```powershell
python -B tools/check_core.py --zig <zig.exe>
python -B tools/build_release.py --zig <zig.exe> --version <VERSION>
python -B tools/check_prebuilt.py
python -B tools/check_installer_files.py
powershell -NoProfile -File tools/check_installer_ui.ps1
powershell -NoProfile -File tools/check_monado_labels.ps1
powershell -NoProfile -File tools/check_monado_uninstall.ps1 -Python <python.exe>
python -B tools/check_controls.py --install <recomp-folder>
python -B tools/check_dll.py --install <recomp-folder>
python -B tools/check_dll_installer.py --install <recomp-folder>
python -B tools/check_dot_hooks.py --install <recomp-folder> --monado-package <launcher-folder> --monado-install <game-folder>
python -B tools/check_external_host.py --install <recomp-folder> --monado-package <launcher-folder>
```

## Review and delivery

Before opening a ready PR, inspect the full accumulated diff, affected callers
and failure paths, then independently review the change for defects and test
adequacy. Resolve material findings and record coverage gaps. Keep tests with
their behavior changes. Run affected checks after a correction; repeat broader
checks only when the change or remaining uncertainty warrants it. Never weaken
assertions, timeouts or validation to get a passing result.

The final PR head needs green Windows CI and disposition of actual review
findings. A previous head's pass does not qualify new code. CI cannot establish
gameplay acceptance: local signature/asset checks and relevant in-game tests
remain necessary, with unrun cases reported as unrun. Changes to CI itself must
be reviewed as executable code, rather than trusted from check names alone.

Release packaging must exclude personal tools, game files and picker integration.
Do not publish local evidence or instruction files. PR, merge and release are
separate delivery states; use repository protections and applicable authorization.
