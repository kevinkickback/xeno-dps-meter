# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise legacy restore, rollback and ownership refusal in a temporary install."""
from pathlib import Path
import hashlib
import importlib.util
import json
import shutil
import subprocess
import sys
import tempfile
import io
import ast
import ctypes
import os
import textwrap
from types import SimpleNamespace
from contextlib import redirect_stdout
from unittest.mock import patch
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'installer/xc1de'))
sys.path.insert(0, str(ROOT / 'src'))
import deploy
import xeno_dll_build


def main():
    import argparse
    parser = argparse.ArgumentParser(); parser.add_argument('--install', type=Path, required=True); args = parser.parse_args()
    stock = deploy.stock_setup(args.install)
    native = deploy.integration(stock.decode().replace('\r\n', '\n'), (ROOT / 'installer/xc1de/legacy_native_link.txt').read_text())
    parent = ROOT / 'obj/installer-checks'; parent.mkdir(parents=True, exist_ok=True)
    # Reproduce Windows' loaded-DLL lock without loading the player's runtime.
    with tempfile.TemporaryDirectory(prefix='locked-media-', dir=parent) as folder:
        run = Path(folder); source = run / 'package'; destination = run / 'game'
        source.mkdir(); destination.mkdir()
        media = source / 'media-test.dll'
        shutil.copy2(Path(os.environ['SystemRoot']) / 'System32/version.dll', media)
        live_media = destination / media.name; shutil.copy2(media, live_media)
        library = ctypes.WinDLL(str(live_media))
        namespace = {'cur_paths':[media], 'Path':Path, 'install':destination,
                     'shutil':shutil, 'r':SimpleNamespace(dry=False)}
        before = live_media.stat().st_mtime_ns
        try:
            try: exec(textwrap.dedent(deploy.COPY_DLL), namespace)
            except PermissionError: pass
            else: raise AssertionError('Fixture did not reproduce a loaded-DLL overwrite lock')
            exec(textwrap.dedent(deploy.restore_runtime_copy(deploy.COPY_DLL)), namespace)
            assert live_media.stat().st_mtime_ns == before
        finally:
            from _ctypes import FreeLibrary
            FreeLibrary(library._handle)
        # Missing or different media files still use the stock repair path.
        for state in ('different','missing'):
            if state == 'different': live_media.write_bytes(b'damaged')
            else: live_media.unlink()
            exec(textwrap.dedent(deploy.restore_runtime_copy(deploy.COPY_DLL)), namespace)
            assert live_media.read_bytes() == media.read_bytes()
        ast.parse(deploy.restore_runtime_copy(stock.decode().replace('\r\n','\n')))
    # Exercise completion counters through the actual parallel compile adapter.
    import xeno_dps_port as port_progress
    with tempfile.TemporaryDirectory(prefix='compile-progress-', dir=parent) as folder:
        run = Path(folder)
        lift = run / 'build/lift/main'; lift.mkdir(parents=True)
        objects = run / 'objects'; (objects / 'main').mkdir(parents=True)
        sources = {}
        for i in range(2):
            name = f'shard{i}'
            source = lift / (name + '.cpp'); source.write_text('// fixture')
            sources[name] = source
            (objects / 'main' / (name + '.o')).write_bytes(b'stock object')
        rsp = objects / 'objects.rsp'
        rsp.write_text(''.join('"' + str(objects / 'main' / (name + '.o')) + '"\n' for name in sources))
        stub = run / 'stub.cpp'
        stub.write_text('int main(int argc, char **argv) {\n    if (const int rc = check_build_pair()) return rc;\n}')
        compiler = run / 'zig.exe'; compiler.write_bytes(b'compiler fixture')
        include = run / 'include'; include.mkdir()
        header = include / 'ctx.h'; header.write_bytes(b'header fixture')
        compiled = []
        def compile_fixture(command, **kwargs):
            Path(command[command.index('-o')+1]).write_bytes(b'hooked object')
            compiled.append(command[command.index('-c')+1])
        output = io.StringIO()
        with patch.object(port_progress, 'check_main'), \
             patch.object(port_progress, 'prepare_sites', return_value=(lift, sources)), \
             patch.object(port_progress.subprocess, 'run', side_effect=compile_fixture), redirect_stdout(output):
            result, _ = port_progress.prepare(run, compiler, [], include, stub, rsp, 2)
        assert '@xeno-compile 0 2\n' in output.getvalue()
        assert '@xeno-compile 1 2\n' in output.getvalue()
        assert '@xeno-compile 2 2\n' in output.getvalue()
        assert '@xeno-detail Linking game executable' in output.getvalue()
        assert len(result.read_text().splitlines()) == 2
        def prepare_again(flags=None):
            compiled.clear()
            with patch.object(port_progress, 'check_main'), \
                 patch.object(port_progress, 'prepare_sites', return_value=(lift, sources)), \
                 patch.object(port_progress.subprocess, 'run', side_effect=compile_fixture), redirect_stdout(io.StringIO()):
                port_progress.prepare(run, compiler, flags or [], include, stub, rsp, 2)
            return len(compiled)
        assert prepare_again() == 0
        sources['shard0'].with_suffix('.o').write_bytes(b'corrupted cached object')
        assert prepare_again() == 1
        sources['shard0'].write_text('// changed source')
        assert prepare_again() == 1
        header.write_bytes(b'changed header')
        assert prepare_again() == 2
        compiler.write_bytes(b'changed compiler')
        assert prepare_again() == 2
        assert prepare_again(['-O2']) == 2
        assert prepare_again(['-O2']) == 0
    # A genuinely fresh install must create its own backup, then uninstall even
    # if that backup folder was subsequently removed as temporary build data.
    with tempfile.TemporaryDirectory(prefix='fresh-', dir=parent) as folder:
        run = Path(folder)
        setup = run / 'app/engine/xc1de_setup.py'
        setup.parent.mkdir(parents=True)
        setup.write_bytes(stock)
        (run / 'build').mkdir()
        (run / 'build/install-manifest.json').write_text('{}')
        exe = run / 'xc1de_boot.exe'; exe.write_bytes(b'fresh stock executable')
        (run / 'xeno-dps.ini').write_text('[Overlay]\nX=42\n')
        include = run / 'app/third_party/nxrecomp/recomp/include/nxrecomp'
        include.mkdir(parents=True)
        shutil.copy2(args.install / 'app/third_party/nxrecomp/recomp/include/nxrecomp/ctx.h', include / 'ctx.h')
        other = run / 'mods/Other Mod/keep.bin'; other.parent.mkdir(parents=True); other.write_bytes(b'keep')
        assert not (run / 'work').exists()
        assert not deploy.legacy_install(run)
        assert deploy.stock_setup(run) == stock
        deploy.uninstall(run)  # Fresh/uninstalled folders need no backup either.
        assert not (run / 'work').exists() and setup.read_bytes() == stock
        payload = [b'fresh DLL']
        def build_fresh(target, zig, include, output, **kwargs):
            output.parent.mkdir(parents=True, exist_ok=True); output.write_bytes(payload[0])
        def rebuild_fresh(install, script):
            if script == setup:
                assert deploy.IMPORT in script.read_text()
                candidate = run / 'candidate.exe'; candidate.write_bytes(b'loader executable')
                spec = importlib.util.spec_from_file_location('fixture_port', setup.parent / 'xeno_dps_port.py')
                port = importlib.util.module_from_spec(spec); spec.loader.exec_module(port)
                port.install_boot(candidate, exe)
            else:
                assert deploy.IMPORT not in script.read_text()
                exe.write_bytes(b'restored stock executable')
        with patch.object(deploy, 'validate_install', return_value=('runtime', 0)), \
             patch.object(deploy.subprocess, 'run', return_value=subprocess.CompletedProcess([], 0)), \
             patch.object(deploy, 'rebuild', side_effect=rebuild_fresh), \
             patch.object(xeno_dll_build, 'build_dll', side_effect=build_fresh):
            deploy.install_loadable(run)
            backup = run / 'xeno/backup'
            assert (backup / 'xc1de_setup.py').read_bytes() == stock
            assert not (backup / 'xc1de_boot.exe').exists()
            assert not (backup / 'install-manifest.json').exists()
            assert not (run / 'xeno/rollback').exists()
            assert (run / 'xeno.ini').read_text().startswith('[Overlay]\nX=42\n')
            assert 'QuickArts=1' in (run / 'xeno.ini').read_text()
            assert not (run / 'xeno-dps.ini').exists()
            obsolete = run / 'app/engine/xeno_payload.cpp'
            obsolete.write_bytes(b'previous source-built payload')
            record_path = run / 'build/xeno-dps/payload.json'
            previous = json.loads(record_path.read_text())
            previous['files']['app/engine/xeno_payload.cpp'] = hashlib.sha256(obsolete.read_bytes()).hexdigest()
            legacy_prompts = []
            for name in ('NOTICE.md', 'prompts.py'):
                relative = 'app/engine/third_party/monado/' + name
                path = run / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes((ROOT / 'src/third_party/monado' / name).read_bytes())
                previous['files'][relative] = hashlib.sha256(path.read_bytes()).hexdigest()
                legacy_prompts.append(path)
            record_path.write_text(json.dumps(previous))
            unknown = run / 'app/engine/third_party/other-mod/keep.txt'
            unknown.parent.mkdir(parents=True); unknown.write_text('keep other mod')
            exe_before = exe.read_bytes()
            backup_before = (backup / 'xc1de_setup.py').read_bytes()
            payload[0] = b'updated DLL'
            loader_record = run / 'build/xeno-dps/loader.json'
            record = json.loads(loader_record.read_text())
            record['fingerprint'] += ['old adapter hash', 'old signature hash', 'old build helper hash']
            loader_record.write_text(json.dumps(record))
            copy_file = shutil.copy2
            def copy_without_exe(source, destination, *args, **kwargs):
                assert Path(source) != exe, 'Compatible DLL update copied the large unchanged executable'
                return copy_file(source, destination, *args, **kwargs)
            with patch.object(deploy, 'rebuild', side_effect=AssertionError('DLL update tried to relink')), \
                 patch.object(shutil, 'copy2', side_effect=copy_without_exe):
                deploy.install_loadable(run, mod_only=True)
            assert exe.read_bytes() == exe_before
            assert (backup / 'xc1de_setup.py').read_bytes() == backup_before
            assert (run / 'xeno-combat-tools.dll').read_bytes() == b'updated DLL'
            assert not obsolete.exists()
            assert not any(path.exists() for path in legacy_prompts)
            assert unknown.read_text() == 'keep other mod'
            # A changed hook contract (e.g. older hook sets -> the live DoT set) must relink,
            # preserve preferences/traces and leave uninstall's stock recovery intact.
            current_loader = json.loads(loader_record.read_text())
            saved_ini = (run / 'xeno.ini').read_bytes() + b'\n[Diagnostics]\nHPVerification=1\n'
            (run / 'xeno.ini').write_bytes(saved_ini)
            trace = run / 'xeno/diagnostics/hp-previous.jsonl'; trace.parent.mkdir(parents=True)
            trace.write_bytes(b'older diagnostic trace')
            history = run / 'xeno/history/battle-previous.json'; history.parent.mkdir(parents=True)
            history.write_bytes(b'older battle history')
            for old_contract in ('prior-34-site-contract', 'prior-41-site-contract', None):
                old_record = dict(current_loader)
                if old_contract is None: old_record.pop('fingerprint', None)
                else: old_record['fingerprint'] = [old_contract]
                loader_record.write_text(json.dumps(old_record))
                before_files = {p.relative_to(run).as_posix(): p.read_bytes() for p in run.rglob('*') if p.is_file()}
                try: deploy.install_loadable(run, mod_only=True)
                except ValueError as error: assert 'relink' in str(error) or 'loader' in str(error)
                else: raise AssertionError('Changed contract was accepted as a DLL-only update')
                assert all((run / name).read_bytes() == data for name, data in before_files.items())
                def fail_contract_rebuild(install, script):
                    exe.write_bytes(b'failed replacement executable')
                    raise RuntimeError('forced changed-contract rebuild failure')
                with patch.object(deploy, 'rebuild', side_effect=fail_contract_rebuild):
                    try: deploy.install_loadable(run)
                    except RuntimeError as error: assert 'changed-contract' in str(error)
                    else: raise AssertionError('Changed-contract rebuild failure was ignored')
                assert all((run / name).read_bytes() == data for name, data in before_files.items())
                with patch.object(deploy, 'rebuild', wraps=rebuild_fresh) as relink:
                    deploy.install_loadable(run)
                    assert relink.call_count == 1
                current_loader = json.loads(loader_record.read_text())
                assert current_loader['fingerprint'][0] not in ('prior-34-site-contract', 'prior-41-site-contract')
                assert (run / 'xeno.ini').read_bytes() == saved_ini
                assert trace.read_bytes() == b'older diagnostic trace' and history.read_bytes() == b'older battle history'
                assert (backup / 'xc1de_setup.py').read_bytes() == backup_before
            for file in backup.iterdir(): file.unlink()
            backup.rmdir()
            # Detection and recovery must not require a pre-existing backup.
            assert not deploy.legacy_install(run)
            assert deploy.stock_setup(run) == stock
            # Unknown modifications cannot be recovered or overwritten.
            live = setup.read_bytes()
            setup.write_bytes(live + b'\n# unrelated integration\n')
            try: deploy.uninstall(run)
            except ValueError: pass
            else: raise AssertionError('Unknown setup edits were removed without a backup')
            assert not backup.exists()
            assert (run / 'xeno-combat-tools.dll').read_bytes() == b'updated DLL'
            setup.write_bytes(live)
            deploy.uninstall(run)
            assert setup.read_bytes() == stock and not (run / 'xeno-combat-tools.dll').exists()
            assert not (run / 'app/engine/third_party/monado').exists()
            assert not (run / 'xeno-combat-tools.dll.sha256').exists()
            assert not (backup / 'xc1de_boot.exe').exists()  # Never call a modded EXE stock.
            assert other.read_bytes() == b'keep'
            assert trace.read_bytes() == b'older diagnostic trace' and history.read_bytes() == b'older battle history'
            assert not (run / 'xeno/backup').exists()
            assert not (run / 'xeno.ini').exists()
            assert not (run / 'build/xeno-dps').exists()
            # Reinstall when the setup backup is missing also recovers safely.
            setup.write_bytes(live)
            assert not backup.exists()
            deploy.install_loadable(run)
            assert (backup / 'xc1de_setup.py').read_bytes() == stock
            assert not (run / 'xeno/rollback').exists()
            assert other.read_bytes() == b'keep'
        # All recognized earlier integrations can recover the same exact setup.
        (backup / 'xc1de_setup.py').unlink(); backup.rmdir()
        for link in (deploy.PORT_LINK, *deploy.legacy_links()):
            for newline in ('\n', '\r\n'):
                text = stock.decode().replace('\r\n', '\n')
                setup.write_bytes(deploy.integration(text, link).replace('\n', newline).encode())
                assert deploy.stock_setup(run) == text.replace('\n', newline).encode()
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
        # Keep this historical fixture independent of the current hook list.
        # A new manifest must not become trusted as a legacy installation.
        legacy_words = (ROOT / 'tests/fixtures/legacy-hook-words.json').read_text(encoding='utf-8').encode('utf-8')
        known = json.loads((ROOT / 'installer/xc1de/legacy_owned.json').read_text())
        assert hashlib.sha256(legacy_words).hexdigest() in known['xeno_hook_words.json']
        put('app/engine/xeno_hook_words.json', legacy_words)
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
        def build(target, zig, include, output, **kwargs):
            output.parent.mkdir(parents=True, exist_ok=True); output.write_bytes(b'candidate mod DLL')
        with patch.object(deploy, 'validate_install', return_value=('runtime', 0)), \
             patch.object(deploy, 'rebuild', side_effect=rebuild), \
             patch.object(deploy.subprocess, 'run', return_value=subprocess.CompletedProcess([], 0)), \
             patch.object(xeno_dll_build, 'build_dll', side_effect=build):
            try: deploy.install_loadable(run)
            except RuntimeError: pass
            else: raise AssertionError('Forced failure was ignored')
        assert events == ['restore-old', 'new-loader']
        retained = list((run / 'xeno/rollback').glob('*/manifest.json'))
        assert len(retained) == 1  # Failed upgrades retain their recovery snapshot.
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
        occupied = run / 'app/engine/xeno_dll.py'
        occupied.write_bytes(b'unrecorded user file')
        with patch.object(deploy, 'validate_install', return_value=('runtime', 0)), \
             patch.object(deploy.subprocess, 'run', return_value=subprocess.CompletedProcess([], 0)):
            try: deploy.install_loadable(run)
            except ValueError: pass
            else: raise AssertionError('An unrecorded new helper was replaced')
        assert occupied.read_bytes() == b'unrecorded user file'
        occupied.unlink()
        put('xeno-combat-tools.dll', b'unrecognized DLL belonging to someone else')
        with patch.object(deploy, 'validate_install', return_value=('runtime', 0)), \
             patch.object(deploy.subprocess, 'run', return_value=subprocess.CompletedProcess([], 0)):
            try: deploy.install_loadable(run)
            except ValueError: pass
            else: raise AssertionError('An unknown DLL was replaced')
        assert (run / 'xeno-combat-tools.dll').read_bytes() == b'unrecognized DLL belonging to someone else'
        assert (run / 'mods/Other Mod/romfs/keep.bin').read_bytes() == b'other mod'
        assert (run / 'nxrt.ini').read_bytes() == b'other mod selections must survive'
    print('PASS: fresh install without backup; reinstall/uninstall recovery; legacy restore; rollback and other-mod preservation; unknown edits refused')


if __name__ == '__main__': main()
