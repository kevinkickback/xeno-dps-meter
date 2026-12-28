# SPDX-License-Identifier: GPL-3.0-or-later
"""Check state/settings migration and scoped cleanup without running a game."""
from pathlib import Path
import hashlib
import json
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'installer'))
import xeno_files as owned


def main():
    with tempfile.TemporaryDirectory(prefix='xeno-files-') as temp:
        root = Path(temp).resolve()
        def put(name, data=b'owned'):
            path = root / name; path.parent.mkdir(parents=True, exist_ok=True); path.write_bytes(data); return path
        other = put('mods/Other Mod/keep.bin', b'other mod')
        game = put('save/current.sav', b'game save')
        ini = put('nxrt.ini', b'cheat selections')
        cache_note = put('build/xeno-dps/notes.txt', b'user file')
        state_note = put('xeno/notes.txt', b'user file')
        put('xeno-dps.ini', b'[Controls]\nDirectArts=0\n')
        owned.settings(root, 'recomp')
        assert (root / 'xeno.ini').read_bytes() == b'[Controls]\nDirectArts=0\n'
        assert not (root / 'xeno-dps.ini').exists()
        # Never overwrite a separately configured new file.
        put('xeno-dps.ini', b'different settings')
        owned.settings(root, 'recomp')
        assert (root / 'xeno-dps.ini').read_bytes() == b'different settings'
        generated = [
            'xeno/backup/xc1de_setup.py', 'work/xeno-dps-xc1de-backup/xc1de_setup.py',
            'xeno-dps-status.tsv', 'xeno-loader-status.tsv', 'xeno-art-debug.tsv',
            'build/xeno-dps/objects.rsp', 'build/xeno-dps/c_0000.o',
            'build/xeno-dps/native-0123456789abcdef/complete.json',
            'build/xeno-dps/native-0123456789abcdef/lift/c_0000.cpp',
            'build/xeno-dps/native-0123456789abcdef/lift/funcs.h',
            'build/xeno-dps/payload-candidate/zig-local/o/key/object.o',
            'build/xeno-dps/payload-candidate/xeno-combat-tools.dll',
        ]
        for name in generated: put(name)
        snapshot = 'xeno/rollback/failed'
        put(snapshot + '/xc1de_boot.exe', b'previous exe')
        put(snapshot + '/manifest.json', json.dumps({'xc1de_boot.exe': hashlib.sha256(b'previous exe').hexdigest()}).encode())
        owned.cleanup(root, 'recomp')
        assert all(not (root / name).exists() for name in generated)
        assert not (root / 'xeno/rollback').exists()
        assert not (root / 'work').exists() and not (root / 'xeno.ini').exists()
        for path, data in ((other, b'other mod'), (game, b'game save'), (ini, b'cheat selections'), (cache_note, b'user file'), (state_note, b'user file')):
            assert path.read_bytes() == data
        cache_note.unlink(); owned.cleanup(root, 'recomp')
        assert not (root / 'build/xeno-dps').exists()
        # Monado migration preserves bytes and leaves unknown state files alone.
        put('monado-data/party-dps/installation.json', b'{}')
        put('monado-data/party-dps/xcde.original.exe', b'original exe')
        put('monado-data/party-dps/notes.txt', b'user note')
        previous = b'previous DLL'; digest = hashlib.sha256(previous).hexdigest()
        put(f'monado-data/party-dps/dll.previous.{digest}.dll', previous)
        put('monado-dps.ini', b'[Overlay]\nX=18\n')
        owned.migrate_monado(root); owned.settings(root, 'monado')
        assert (root / 'xeno/xcde.original.exe').read_bytes() == b'original exe'
        assert (root / 'xeno.ini').read_bytes() == b'[Overlay]\nX=18\n'
        owned.cleanup(root, 'monado')
        assert not (root / 'xeno/installation.json').exists()
        assert not (root / 'xeno/xcde.original.exe').exists()
        assert not (root / 'xeno.ini').exists()
        assert (root / 'monado-data/party-dps/notes.txt').read_bytes() == b'user note'
        assert state_note.read_bytes() == b'user file' and ini.read_bytes() == b'cheat selections'
    print('PASS: xeno.ini/state migration, complete owned cleanup, and preservation of saves, cheats and unknown files')


if __name__ == '__main__':
    main()
