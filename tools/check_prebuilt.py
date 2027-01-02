# SPDX-License-Identifier: GPL-3.0-or-later
"""Check binary-only packages, compatibility refusal and source-free staging."""
from pathlib import Path
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]


def main():
    payloads = ROOT / 'stage/release'
    version = json.loads((payloads / 'Monado/manifest.json').read_text())['version']
    with tempfile.TemporaryDirectory(prefix='xeno-package-') as temp:
        run = Path(temp).resolve()
        archive = run / 'release.zip'
        subprocess.run([sys.executable, '-B', str(ROOT / 'tools/package.py'), '--version', version,
                        '--output', str(archive)], check=True)
        package = run / 'package'
        with ZipFile(archive) as z:
            names = z.namelist()
            assert {name.split('/')[0] for name in names} == {
                'Install Xeno Combat Tools.cmd', 'Uninstall Xeno Combat Tools.cmd', 'README.md', 'installer'}
            assert not any(name.startswith(('src/', 'docs/', 'obj/', 'stage/')) for name in names)
            assert not any(name.endswith(('xeno_payload.cpp', 'xeno_dps.cpp', 'bcdec.h')) for name in names)
            assert len([name for name in names if name.endswith('.dll')]) == 2
            assert not any(any(part in name.lower() for part in ('picker', 'cheat-manager', 'personal-tools', 'local/')) for name in names)
            for name in names:
                if name.endswith(('.dll', 'xeno_loader.cpp')):
                    data = z.read(name)
                    assert b'ItemPickerQueryV1' not in data and b'item-picker.dll' not in data, name
            assert not any(name.endswith(('.exe', '.o', '.lib')) for name in names)
            assert {'installer/licenses/LICENSE','installer/licenses/bcdec.txt'} <= set(names)
            z.extractall(package)
        include = run / 'include'
        shutil.copytree(ROOT / 'src/third_party/nxrecomp/include', include)
        # The bundled embeddable Python excludes the script directory from
        # sys.path, so also exercise the exact CLI used by Monado's installer.
        subprocess.run([sys.executable, '-I', '-B', str(package / 'installer/runtime/xeno_dll.py'),
                        '--target', 'Monado', '--include', str(include), '--output', str(run / 'cli.dll')], check=True)
        # A separate interpreter sees only the extracted runtime support, not
        # the checkout's src/ modules; any compilation attempt fails the check.
        probe = r'''import sys, json, shutil
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0, sys.argv[1])
import xeno_dll
import xeno_dps_signatures
assert 'nxrecomp' not in sys.modules, 'Signature metadata eagerly imported the game lifter'
runtime, include, output = map(Path, sys.argv[1:])
package = runtime.parents[1]
with patch('subprocess.run', side_effect=AssertionError('Installer attempted compilation')):
    for target in ('Monado', 'Recomp'):
        destination = output / target / 'xeno-combat-tools.dll'
        xeno_dll.prepare_dll(target, Path('missing-compiler.exe'), include, destination)
        original = destination.read_bytes()
        directory = package / 'installer/payloads' / target
        manifest = directory / 'manifest.json'
        pristine = manifest.read_bytes()
        good = json.loads(pristine)
        cases = [('target', 'Wrong'), ('context', '0'*64), ('loader', '0'*64),
                 ('sites', '0'*64), ('sha256', '0'*64), ('architecture', 'arm64')]
        for key, value in cases:
            record = dict(good); record[key] = value
            manifest.write_text(json.dumps(record))
            try: xeno_dll.prepare_dll(target, None, include, destination)
            except ValueError: pass
            else: raise AssertionError('Accepted invalid ' + key)
            assert destination.read_bytes() == original
        manifest.write_bytes(pristine)
        dll = directory / 'xeno-combat-tools.dll'
        contents = dll.read_bytes()
        dll.write_bytes(contents[:-1] + bytes([contents[-1] ^ 1]))
        try: xeno_dll.prepare_dll(target, None, include, destination)
        except ValueError: pass
        else: raise AssertionError('Accepted corrupt DLL')
        dll.write_bytes(contents)
        manifest.unlink()
        try: xeno_dll.prepare_dll(target, None, include, destination)
        except ValueError: pass
        else: raise AssertionError('Missing manifest triggered a build')
        manifest.write_bytes(pristine)
    other = package / 'installer/payloads/Recomp/xeno-combat-tools.dll'
    target = package / 'installer/payloads/Monado/xeno-combat-tools.dll'
    shutil.copy2(other, target)
    try: xeno_dll.prepare_dll('Monado', None, include, output / 'wrong.dll')
    except ValueError: pass
    else: raise AssertionError('Accepted swapped target DLL')
'''
        subprocess.run([sys.executable, '-I', '-B', '-c', probe,
                        str(package / 'installer/runtime'), str(include), str(run / 'staged')], check=True)
        integration = r"""import sys, json, shutil, importlib.util, subprocess, hashlib
from pathlib import Path
from unittest.mock import patch
package, game, include = map(Path, sys.argv[1:])
sys.path.insert(0, str(package / 'installer/xc1de'))
sys.path.insert(0, str(package / 'installer/runtime'))
import deploy
engine = game / 'app/engine'
engine.mkdir(parents=True)
stock = ('import sys\nfrom pathlib import Path\n'
         'def fixture_signature(payload, lean_flags):\n'
         '    if True:\n        payload["lift_flags"] = lean_flags\n    return _sha256_bytes(payload)\n'
         'def fixture_link_valid(exe):\n    if not exe.is_file():\n        return False\n    stamp = read_link_stamp(exe)\n'
         'def fixture_copy(r, cur_paths, install):\n' + deploy.COPY_DLL + '\n'
         'def fixture_link(manifest, rtlib, r, exe, argv):\n'
         '    prev_link = manifest.get("link")\n    # Keep the exe\n' + deploy.STOCK_LINK + '\n')
setup = engine / 'xc1de_setup.py'; setup.write_text(stock)
(game / 'build').mkdir()
shutil.copytree(include, game / 'app/third_party/nxrecomp/recomp/include')
exe = game / 'xc1de_boot.exe'; exe.write_bytes(b'stock executable')
other = game / 'mods/Other Mod/keep.txt'; other.parent.mkdir(parents=True); other.write_text('keep')
(game / 'xeno.ini').write_text('[Controls]\nQuickArts=0\n')
def rebuild(install, script):
    if script == setup:
        candidate = game / 'candidate.exe'; candidate.write_bytes(b'loader executable')
        sys.path.insert(0, str(engine))
        spec = importlib.util.spec_from_file_location('fixture_port', engine / 'xeno_dps_port.py')
        port = importlib.util.module_from_spec(spec); spec.loader.exec_module(port)
        port.install_boot(candidate, exe)
    else:
        exe.write_bytes(b'stock executable')
with patch.object(deploy, 'validate_install', return_value=('runtime', 0)), \
     patch.object(deploy.subprocess, 'run', return_value=subprocess.CompletedProcess([], 0)), \
     patch.object(deploy, 'rebuild', side_effect=rebuild):
    deploy.install_loadable(game)
    assert not (engine / 'xeno_dps_meter.cpp').exists()
    assert not (engine / 'xeno_payload.cpp').exists()
    assert not (engine / 'third_party/bcdec').exists()
    assert (game / 'xeno.ini').read_text() == '[Controls]\nQuickArts=0\n'
    before = exe.read_bytes()
    with patch.object(deploy, 'rebuild', side_effect=AssertionError('Compatible update relinked game')):
        deploy.install_loadable(game, mod_only=True)
    assert exe.read_bytes() == before
    deploy.uninstall(game)
    assert exe.read_bytes() == b'stock executable'
    assert not (game / 'xeno-combat-tools.dll').exists()
    assert not (game / 'xeno').exists()
    assert not (engine / 'xeno_dll.py').exists()
    assert other.read_text() == 'keep'
print('PASS: extracted source-free package fresh install, DLL-only update, removal and other-mod preservation')
"""
        # Re-extract pristine payloads after the deliberate corruption probes.
        with ZipFile(archive) as z:
            z.extractall(package)
        subprocess.run([sys.executable, '-I', '-B', '-c', integration,
                        str(package), str(run / 'game'), str(include)], check=True)
        # Packaging must refuse binaries built from a different source tree.
        manifests = payloads / 'Monado/manifest.json'
        original = manifests.read_bytes()
        try:
            bad = json.loads(original); bad['source'] = '0' * 64
            manifests.write_text(json.dumps(bad))
            result = subprocess.run([sys.executable, '-B', str(ROOT / 'tools/package.py'), '--version', version,
                                     '--output', str(run / 'bad.zip')], capture_output=True, text=True)
            assert result.returncode and 'stale' in result.stderr
            assert not (run / 'bad.zip').exists()
        finally:
            manifests.write_bytes(original)
    print('PASS: four-entry binary ZIP; no game assets; source-free staging without a compiler; corrupt, wrong-target, ABI and stale-build rejection')


if __name__ == '__main__':
    main()
