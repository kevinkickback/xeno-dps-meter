# SPDX-License-Identifier: GPL-3.0-or-later
"""Check state/settings migration and scoped cleanup without running a game."""
from pathlib import Path
import hashlib
import json
import sys
import tempfile
import io
import time
from contextlib import redirect_stdout
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'installer'))
import xeno_files as owned


def main():
    output = io.StringIO()
    with patch.dict('os.environ', {'XENO_INSTALL_PROGRESS': '1'}), redirect_stdout(output):
        try:
            with owned.heartbeat(interval=.01):
                time.sleep(.05)
                raise RuntimeError('fixture failure')
        except RuntimeError:
            pass
        finished = output.getvalue()
        time.sleep(.03)
        assert output.getvalue() == finished  # No stale worker after failure.
    assert '@xeno-heartbeat\n' in finished
    with tempfile.TemporaryDirectory(prefix='xeno-files-') as temp:
        root = Path(temp).resolve()
        fresh=root/'fresh-recomp';fresh.mkdir()
        owned.settings(fresh,'recomp')
        defaults=(fresh/'xeno.ini').read_text()
        assert 'DpsMeter=1\n' in defaults and 'ComboArtsCooldowns=1\n' in defaults
        (fresh/'xeno.ini').write_text('[Overlay]\nDpsMeter=0\nComboArtsCooldowns=0\n[Controls]\nQuickArts=0\n')
        owned.settings(fresh,'recomp')
        assert (fresh/'xeno.ini').read_text()=='[Overlay]\nDpsMeter=0\nComboArtsCooldowns=0\n[Controls]\nQuickArts=0\n'
        def put(name, data=b'owned'):
            path = root / name; path.parent.mkdir(parents=True, exist_ok=True); path.write_bytes(data); return path
        other = put('mods/Other Mod/keep.bin', b'other mod')
        game = put('save/current.sav', b'game save')
        ini = put('nxrt.ini', b'cheat selections')
        cache_note = put('build/xeno-dps/notes.txt', b'user file')
        state_note = put('xeno/notes.txt', b'user file')
        put('xeno-dps.ini', b'[Controls]\nDirectArts=0\n')
        owned.settings(root, 'recomp')
        assert (root / 'xeno.ini').read_bytes() == b'[Controls]\nQuickArts=0\n'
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
            'build/xeno-dps/native-0123456789abcdef/compiled.json',
            'build/xeno-dps/native-0123456789abcdef/compiled.json.tmp',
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
        assert (root / 'xeno.ini').read_bytes().startswith(b'[Overlay]\nX=18\n')
        assert b'QuickArts=1' in (root / 'xeno.ini').read_bytes()
        owned.cleanup(root, 'monado')
        assert not (root / 'xeno/installation.json').exists()
        assert not (root / 'xeno/xcde.original.exe').exists()
        assert not (root / 'xeno.ini').exists()
        assert (root / 'monado-data/party-dps/notes.txt').read_bytes() == b'user note'
        assert state_note.read_bytes() == b'user file' and ini.read_bytes() == b'cheat selections'
        for direct, diamond, expected in ((1, 1, 1), (1, 0, 0), (0, 1, 0), (0, 0, 0)):
            put('xeno.ini', f'; keep comment\r\n[Overlay]\r\nX=42\r\n[Controls]\r\nDirectArts={direct}\r\nDiamondArts={diamond}\r\nOtherOption=7\r\n'.encode())
            owned.settings(root, 'recomp')
            migrated = (root / 'xeno.ini').read_bytes()
            assert f'QuickArts={expected}\r\n'.encode() in migrated
            assert b'DirectArts=' not in migrated and b'DiamondArts=' not in migrated
            assert migrated.startswith(b'; keep comment\r\n') and b'OtherOption=7' in migrated and b'X=42' in migrated
            owned.settings(root, 'recomp')
            assert (root / 'xeno.ini').read_bytes() == migrated
        put('xeno.ini', b'[Controls]\nQuickArts=1\nDirectArts=0\nDiamondArts=0\n')
        owned.settings(root, 'monado')
        assert (root / 'xeno.ini').read_bytes() == b'[Controls]\nQuickArts=1\n'
        put('monado-data/profiles/New/mods/Xeno Combat Tools/cheats/BB7B2F62784F5FAA.txt')
        selected = put('monado-data/profiles/New/mods/.cheats_enabled.tsv', b'\xef\xbb\xbfOther Mod\tKeep\r\n')
        disabled = put('monado-data/profiles/New/mods/.disabled.txt', b'Other Mod\r\nXeno Combat Tools\r\n')
        owned.monado_defaults(root, 'New')
        rows = selected.read_bytes()
        assert rows.startswith(b'\xef\xbb\xbfOther Mod\tKeep\r\n')
        for title in (b'Show DPS Meter', b'Show Combo Arts Cooldowns', b'Quick Arts'):
            assert rows.count(b'Xeno Combat Tools\t' + title + b'\r\n') == 1
        assert disabled.read_bytes() == b'Other Mod\r\n'
        owned.monado_defaults(root, 'New')
        assert selected.read_bytes() == rows
    print('PASS: xeno.ini/state migration, complete owned cleanup, and preservation of saves, cheats and unknown files')


if __name__ == '__main__':
    main()
