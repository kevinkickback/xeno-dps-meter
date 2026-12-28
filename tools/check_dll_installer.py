# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise legacy restore, rollback and ownership refusal in a temporary install."""
from pathlib import Path
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
from unittest.mock import patch
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'installer/xc1de'))
sys.path.insert(0, str(ROOT / 'src'))
import deploy
import xeno_dll_build


def main():
    import argparse
    parser = argparse.ArgumentParser(); parser.add_argument('--install', type=Path, required=True); args = parser.parse_args()
    stock = (args.install / 'work/xeno-dps-xc1de-backup/xc1de_setup.py').read_bytes()
    native = deploy.integration(stock.decode().replace('\r\n', '\n'), (ROOT / 'installer/xc1de/legacy_native_link.txt').read_text())
    parent = ROOT / 'obj/installer-checks'; parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='owned-', dir=parent) as folder:
        run = Path(folder)
        def put(name, data):
            p = run / name; p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(data)
        put('app/engine/xc1de_setup.py', native.encode())
        put('work/xeno-dps-xc1de-backup/xc1de_setup.py', stock)
        put('xc1de_boot.exe', b'prior executable with other mods')
        put('build/xeno-dps/boot.sha256', hashlib.sha256((run / 'xc1de_boot.exe').read_bytes()).hexdigest().encode())
        put('mods/Other Mod/romfs/keep.bin', b'other mod')
        put('app/engine/unrelated-plugin.py', b'other integration file')
        put('nxrt.ini', b'other mod selections must survive')
        put('app/engine/xeno_hook_words.json', (ROOT / 'src/xeno_hook_words.json').read_bytes())
        put('app/third_party/nxrecomp/recomp/include/nxrecomp/ctx.h', (args.install / 'app/third_party/nxrecomp/recomp/include/nxrecomp/ctx.h').read_bytes())
        originals = {p.relative_to(run).as_posix(): p.read_bytes() for p in run.rglob('*') if p.is_file()}
        assert deploy.legacy_install(run)
        events = []
        def rebuild(install, setup):
            if setup.name == 'xeno_restore_prior.py':
                events.append('restore-old')
                (run / 'xc1de_boot.exe').write_bytes(b'stock executable retaining selected other mods')
            else:
                events.append('new-loader')
                assert events == ['restore-old', 'new-loader']
                raise RuntimeError('forced loader build failure')
        def build(target, zig, include, output):
            output.parent.mkdir(parents=True, exist_ok=True); output.write_bytes(b'candidate mod DLL')
        with patch.object(deploy, 'validate_install', return_value=('runtime', 0)), \
             patch.object(deploy, 'rebuild', side_effect=rebuild), \
             patch.object(deploy.subprocess, 'run', return_value=subprocess.CompletedProcess([], 0)), \
             patch.object(xeno_dll_build, 'build_dll', side_effect=build):
            try: deploy.install_loadable(run)
            except RuntimeError: pass
            else: raise AssertionError('Forced failure was ignored')
        assert events == ['restore-old', 'new-loader']
        for name, data in originals.items(): assert (run / name).read_bytes() == data, name
        assert not (run / 'xeno-combat-tools.dll').exists()
        assert not (run / 'app/engine/xeno_loader.cpp').exists()
        # Unknown DLLs, setup edits and mod-owned source edits must stop before cleanup.
        (run / 'app/engine/xc1de_setup.py').write_text(native + '\n# another mod integration\n')
        try: deploy.legacy_install(run)
        except ValueError: pass
        else: raise AssertionError('Unknown setup changes were overwritten')
        (run / 'app/engine/xc1de_setup.py').write_bytes(originals['app/engine/xc1de_setup.py'])
        (run / 'app/engine/xeno_hook_words.json').write_text('{}')
        try: deploy.legacy_install(run)
        except ValueError: pass
        else: raise AssertionError('Unknown source changes were removed')
        (run / 'app/engine/xeno_hook_words.json').write_bytes(originals['app/engine/xeno_hook_words.json'])
        put('xeno-combat-tools.dll', b'unrecognized DLL belonging to someone else')
        with patch.object(deploy, 'validate_install', return_value=('runtime', 0)), \
             patch.object(deploy.subprocess, 'run', return_value=subprocess.CompletedProcess([], 0)):
            try: deploy.install_loadable(run)
            except ValueError: pass
            else: raise AssertionError('An unknown DLL was replaced')
        assert (run / 'xeno-combat-tools.dll').read_bytes() == b'unrecognized DLL belonging to someone else'
        assert (run / 'mods/Other Mod/romfs/keep.bin').read_bytes() == b'other mod'
        assert (run / 'nxrt.ini').read_bytes() == b'other mod selections must survive'
    print('PASS: legacy restored before DLL install; forced failure restores owned files and preserves other mods/settings; unknown edits refused')


if __name__ == '__main__': main()
