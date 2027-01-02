# SPDX-License-Identifier: GPL-3.0-or-later
"""Package verified prebuilt DLLs and minimal installer support."""
import argparse
from pathlib import Path
import re
import json
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from build_release import source_fingerprint

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
from xeno_dll import validate_prebuilt

# The ZIP has exactly two CMDs, README.md, and installer/ at its root.
FILES = (
    'Install Xeno Combat Tools.cmd', 'Uninstall Xeno Combat Tools.cmd',
    'installer/Manage Xeno Combat Tools.ps1', 'installer/Progress.ps1', 'installer/xeno_files.py',
    'installer/monado-next/Install Monado Combat Tools.ps1', 'installer/monado-next/build.py',
    'installer/monado-next/BB7B2F62784F5FAA.txt', 'installer/xc1de/deploy.py',
    'installer/xc1de/legacy_native_link.txt', 'installer/xc1de/legacy_owned.json',
    'installer/xc1de/xeno_dps_port.py',
)
SUPPORT = ('xeno_dll.py', 'xeno_hook_build.py', 'xeno_hook_sites.def', 'xeno_hook_words.json',
           'xeno_dps_signatures.py', 'xeno_mod_api.h', 'xeno_loader.cpp', 'xeno_hook_contract.h')
README = """# Xeno Combat Tools {version}

For **Monado Next 0.1.7** and **XC1DE NS2 Recomp 0.0.4** on Windows x64,
with a completed Switch 2 Edition 2.0.0 game setup.

## Install

1. Close the game and extract the **entire ZIP** into its own folder.
   Keep `installer/` beside the two CMD files.
2. Run **Install Xeno Combat Tools.cmd** and choose your recomp.
3. Select the **game executable**:
   - Monado Next: **xcde.exe**, normally inside **Game files**.
   - Recomp: **xc1de_boot.exe**.
   If asked, select Monado's original launcher folder containing VERSION and tools.
4. Wait for completion, then start the game with your usual launcher.

The first install can take a few minutes. Keep the original recomp tools
and build folders; **no separate Python or compiler installation is required**.

## Upgrade

Close the game, extract the new ZIP into a fresh folder, and run its
**Install Xeno Combat Tools.cmd** against the same game executable.
You do not need to uninstall first. Existing mod settings are preserved.

## Uninstall

Close the game and run **Uninstall Xeno Combat Tools.cmd**.
Choose the same game executable. Saves and other mods are preserved.

## Shortcuts

| Action | Keyboard | Controller |
|---|---|---|
| Toggle Quick Arts | F2 | Hold Select / View / Minus, then click R3 |
| Show/hide meter | Shift + F2 | Tap L3 + R3 |
| Unlock meter movement | Ctrl + F2 | Hold L3 + R3 |
| Move unlocked meter | Arrow keys | D-pad |
| Resize unlocked meter | + / − | L / R shoulders |
| Lock meter position | Ctrl + F2 | B / Cancel |

Hold **LT + RT / ZL + ZR / L2 + R2** to access Talent Arts and other center
actions. While held, use Up/Down to select and Confirm to activate.
Release both triggers to resume Quick Arts.

## Feature settings

**Monado Next:** **F1 > Cheats > Xeno Combat Tools** enables or disables
each feature. Quick Arts shortcuts work while its F1 switch is enabled.

**Recomp:** Edit **xeno.ini** beside the game executable. Use `1` to enable
or `0` to disable; changes are picked up during play:

```ini
[Overlay]
DpsMeter=1
ComboArtsCooldowns=1

[Controls]
QuickArts=1
```

## Installation problems

Check **%LOCALAPPDATA%/Xeno Combat Tools/install.log** or **uninstall.log**.
Keep the complete extracted package and the game's original setup tools.
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--version', required=True)
    parser.add_argument('--payload-dir', type=Path, default=ROOT / 'stage/release')
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if not re.fullmatch(r'(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)', args.version):
        parser.error('--version must use MAJOR.MINOR.PATCH')
    if args.version != (ROOT / 'VERSION').read_text(encoding='utf-8').strip():
        parser.error('--version must match VERSION')
    destination = args.output or ROOT / 'dist' / f'Xeno-Combat-Tools-{args.version}.zip'
    contents = {'README.md': README.format(version=args.version).encode('utf-8')}
    contents['installer/licenses/SOURCE.txt'] = (
        'Xeno Combat Tools is licensed GPL-3.0-or-later. See LICENSE and the third-party notices in this folder.\n'
        'Corresponding source: https://github.com/kevinkickback/xeno-dps-meter/archive/refs/tags/v'
        + args.version + '.zip\nAlso available in the same GitHub release under Source code.\n'
    ).encode('utf-8')
    def add(name, path):
        if path.resolve(strict=True) != path or not path.is_file():
            raise ValueError(f'Release input must be a regular file: {path}')
        contents[name] = path.read_bytes()
    for name in FILES: add(name, ROOT / name)
    for name in SUPPORT: add('installer/runtime/' + name, ROOT / 'src' / name)
    add('installer/VERSION', ROOT / 'VERSION')
    add('installer/licenses/LICENSE', ROOT / 'LICENSE')
    for library in ('monado', 'nxrt', 'nxrecomp'):
        add(f'installer/licenses/{library}.md', ROOT / f'src/third_party/{library}/NOTICE.md')
    # Retain bcdec's complete dual-license text without shipping its implementation.
    bcdec = (ROOT / 'src/third_party/bcdec/bcdec.h').read_text(encoding='utf-8')
    start = bcdec.index('ALTERNATIVE A - MIT License')
    contents['installer/licenses/bcdec.txt'] = bcdec[start:].encode('utf-8')
    source = source_fingerprint()
    include = ROOT / 'src/third_party/nxrecomp/include'
    for target in ('Monado', 'Recomp'):
        directory = args.payload_dir.resolve() / target
        dll = validate_prebuilt(target, directory, include)
        record = json.loads((directory / 'manifest.json').read_text())
        if record.get('version') != args.version or record.get('source') != source:
            raise ValueError(f'{target} DLL is stale or built for another release; rerun tools/build_release.py.')
        for path in (dll, directory / 'manifest.json'):
            add(f'installer/payloads/{target}/{path.name}', path)
    destination.parent.mkdir(parents=True, exist_ok=True)
    with ZipFile(destination, 'w', ZIP_DEFLATED) as archive:
        for name, data in sorted(contents.items()):
            entry = ZipInfo(name, (2026, 1, 1, 0, 0, 0))
            archive.writestr(entry, data, compress_type=ZIP_DEFLATED)
    print(destination)


if __name__ == '__main__':
    main()
