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

Quick Arts, a party DPS meter, and companion combo Art cooldowns for
**Monado Next 0.1.7** and **XC1DE NS2 Recomp 0.0.4**, Windows x64.
Requires a completed Switch 2 Edition 2.0.0 game setup.

## Install or update

1. Close the game. Extract the **entire ZIP** into its own folder.
2. Run **Install Xeno Combat Tools.cmd** and choose your recomp.
3. Select the actual game executable: **xcde.exe** for Monado Next (normally
   inside **Game files**), or **xc1de_boot.exe** for recomp. If requested,
   select Monado's original launcher folder containing VERSION and tools.
4. Wait for completion, then use your usual launcher.

Both DLLs are prebuilt. First installation still builds the game-side loader;
compatible updates replace only the mod DLL. Keep the original recomp tools
and build folders: the installer uses their bundled Python and compiler.
**No separate Python or compiler installation is required.**

## Controls and settings

| Action | Keyboard | Controller |
|---|---|---|
| Toggle Quick Arts | F2 | Hold Select / View / Minus, then click R3 |
| Show/hide meter | Shift + F2 | Tap L3 + R3 |
| Unlock/lock meter movement | Ctrl + F2 | Hold L3 + R3; B / Cancel locks |

Hold **LT + RT / ZL + ZR / L2 + R2** for center/Talent Art options.
While held, use Up/Down to select and Confirm to activate.

Monado Next: **F1 > Cheats > Xeno Combat Tools** controls each feature.
Recomp: edit **xeno.ini** beside the game executable; set these to 1 or 0:

```ini
[Overlay]
DpsMeter=1
ComboArtsCooldowns=1
[Controls]
QuickArts=1
```

## Remove or troubleshoot

Close the game and run **Uninstall Xeno Combat Tools.cmd**. Select the same
executable. Removal preserves saves and other mods.

Keep the whole installer folder with the CMDs; do not copy just a DLL into
a fresh game. Details: %LOCALAPPDATA%/Xeno Combat Tools/install.log or
uninstall.log. The first loader build can take a few minutes; elapsed time
continues updating. Unknown changes stop the installer for safe recovery.

[Full guide](https://github.com/kevinkickback/xeno-dps-meter/blob/v{version}/docs/installation.md)

## License and source

GPL-3.0-or-later. License and third-party notices are in installer/licenses/.
[Corresponding source](https://github.com/kevinkickback/xeno-dps-meter/archive/refs/tags/v{version}.zip)
is also available through the same GitHub release's Source code downloads.
Only mod DLLs and minimal loader/installer support are included here;
no game executable, lifted game code or game assets are distributed.
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--version', required=True)
    parser.add_argument('--payload-dir', type=Path, default=ROOT / 'stage/release')
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if not re.fullmatch(r'(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)', args.version):
        parser.error('--version must use MAJOR.MINOR.PATCH')
    destination = args.output or ROOT / 'dist' / f'Xeno-Combat-Tools-{args.version}.zip'
    contents = {'README.md': README.format(version=args.version).encode('utf-8')}
    def add(name, path):
        if path.resolve(strict=True) != path or not path.is_file():
            raise ValueError(f'Release input must be a regular file: {path}')
        contents[name] = path.read_bytes()
    for name in FILES: add(name, ROOT / name)
    for name in SUPPORT: add('installer/runtime/' + name, ROOT / 'src' / name)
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
