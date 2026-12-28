# SPDX-License-Identifier: GPL-3.0-or-later
"""Migrate and remove explicitly owned installer files; preserve unknown files."""
import argparse
import configparser
import hashlib
import os
from pathlib import Path
import re
import shutil
from contextlib import contextmanager
import threading


def progress(percent, message):
    if os.environ.get('XENO_INSTALL_PROGRESS') == '1':
        print(f'@xeno-progress {percent} {message}', flush=True)
    else:
        filled = max(0, min(20, percent // 5))
        print(f'[{"=" * filled}{" " * (20 - filled)}] {percent:3}%  {message}', flush=True)


@contextmanager
def heartbeat(interval=1.0):
    """Keep the installer display alive while child compilers are silent."""
    stopped = threading.Event()
    worker = None
    if os.environ.get('XENO_INSTALL_PROGRESS') == '1':
        def pulse():
            while not stopped.wait(interval):
                print('@xeno-heartbeat', flush=True)
        worker = threading.Thread(target=pulse, daemon=True)
        worker.start()
    try:
        yield
    finally:
        stopped.set()
        if worker: worker.join()


def monado_defaults(root, profile):
    if not profile or not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9 _.-]{0,63}', profile) or profile.endswith((' ', '.')):
        raise ValueError('Invalid Monado profile name.')
    mods = safe(root, root / 'monado-data/profiles' / profile / 'mods')
    if not (mods / 'Xeno Combat Tools/cheats/BB7B2F62784F5FAA.txt').is_file():
        raise ValueError('Install the Combat Tools package before selecting its defaults.')
    selected = safe(root, mods / '.cheats_enabled.tsv')
    data = selected.read_bytes() if selected.exists() else b''
    bom = b'\xef\xbb\xbf' if data.startswith(b'\xef\xbb\xbf') else b''
    body = data[len(bom):]
    eol = b'\r\n' if b'\r\n' in body else b'\n'
    choices = (b'Show DPS Meter', b'Show Combo Arts Cooldowns', b'Quick Arts')
    rows = [b'Xeno Combat Tools\t' + title for title in choices]
    kept = [line for line in body.splitlines(keepends=True) if line.rstrip(b'\r\n') not in rows]
    body = b''.join(kept)
    if body and not body.endswith((b'\n', b'\r')): body += eol
    selected.write_bytes(bom + body + eol.join(rows) + eol)
    disabled = safe(root, mods / '.disabled.txt')
    if disabled.is_file():
        data = disabled.read_bytes()
        bom = b'\xef\xbb\xbf' if data.startswith(b'\xef\xbb\xbf') else b''
        disabled.write_bytes(bom + b''.join(line for line in data[len(bom):].splitlines(keepends=True)
            if line.rstrip(b'\r\n') != b'Xeno Combat Tools'))


def safe(root, path):
    root = root.resolve()
    if path.is_symlink() or path.resolve() != path.absolute() or not path.resolve().is_relative_to(root):
        raise ValueError(f'Redirected mod path will not be changed: {path}')
    return path


def files(root, folder):
    safe(root, folder)
    if not folder.exists():
        return
    for base, dirs, names in os.walk(folder, followlinks=False):
        dirs[:] = [name for name in dirs if safe(root, Path(base) / name)]
        for name in names:
            yield safe(root, Path(base) / name)


def empty_dirs(root, folder):
    safe(root, folder)
    if not folder.exists():
        return
    for base, _, _ in os.walk(folder, topdown=False, followlinks=False):
        safe(root, Path(base))
        try:
            Path(base).rmdir()
        except OSError:
            pass  # Unknown files and their directories survive.


def move_file(root, source, target):
    safe(root, source); safe(root, target)
    if not source.is_file():
        return
    if target.exists() and target.read_bytes() != source.read_bytes():
        raise ValueError(f'Conflicting mod files; neither was overwritten: {source}, {target}')
    target.parent.mkdir(parents=True, exist_ok=True)
    if not target.exists():
        shutil.copy2(source, target)
    source.unlink()


def settings(root, target):
    old = root / ('xeno-dps.ini' if target == 'recomp' else 'monado-dps.ini')
    # An explicitly configured new file wins; do not overwrite either file.
    if old.is_file() and not (root / 'xeno.ini').exists():
        move_file(root, old, root / 'xeno.ini')
    config = safe(root, root / 'xeno.ini')
    if not config.exists():
        text = '[Overlay]\nX=-2\nY=-1\n'
        if target == 'recomp': text += 'DpsMeter=1\nComboArtsCooldowns=1\n'
        text += '\n[Controls]\nQuickArts=1\n'
        config.write_text(text, encoding='utf-8')
    # Migrate only our control keys, retaining unrelated preferences/comments.
    raw = config.read_bytes()
    text = raw.decode('utf-8-sig')
    parsed = configparser.ConfigParser(interpolation=None, strict=False, inline_comment_prefixes=(';', '#'))
    parsed.read_string(text)
    section = next((name for name in parsed.sections() if name.lower() == 'controls'), None)
    if section:
        direct = parsed.getint(section, 'DirectArts', fallback=1) == 1
        diamond = parsed.getint(section, 'DiamondArts', fallback=int(direct)) == 1
        enabled = parsed.getint(section, 'QuickArts', fallback=int(direct and diamond)) == 1
    else:
        enabled = True
    eol = '\r\n' if '\r\n' in text else '\n'
    output = []; in_controls = inserted = False
    for line in text.splitlines(keepends=True):
        heading = re.match(r'^\s*\[([^]]+)\]', line)
        if heading:
            in_controls = heading[1].lower() == 'controls'
            output.append(line)
            if in_controls and not inserted:
                if not line.endswith(('\n', '\r')): output.append(eol)
                output.append(f'QuickArts={int(enabled)}{eol}'); inserted = True
        elif not (in_controls and re.match(r'^\s*(?:DirectArts|DiamondArts|QuickArts)\s*=', line, re.I)):
            output.append(line)
    if not inserted:
        output.append(f'{eol}[Controls]{eol}QuickArts={int(enabled)}{eol}')
    migrated = (b'\xef\xbb\xbf' if raw.startswith(b'\xef\xbb\xbf') else b'') + ''.join(output).encode('utf-8')
    if migrated != raw:
        config.write_bytes(migrated)
    if target == 'monado':
        # These are transaction history, not the required original EXE. This
        # action is called only after a successful installation.
        for path in list(files(root, root / 'xeno')):
            match = re.fullmatch(r'(?:xcde|dll)\.previous\.([0-9a-fA-F]{64})\.(?:exe|dll)', path.name)
            if path.parent == root / 'xeno' and match and hashlib.sha256(path.read_bytes()).hexdigest().lower() == match[1].lower():
                path.unlink()


def monado_state_name(name):
    return name in ('installation.json', 'xcde.original.exe', 'sites-exe.original.sha256') or bool(re.fullmatch(
        r'(?:xcde\.previous\.[0-9a-fA-F]{64}\.exe|dll\.previous\.[0-9a-fA-F]{64}\.dll|[A-Za-z0-9 _.-]+\.cheats\.before-quick-arts\.[0-9a-fA-F]+\.tsv)', name))


def migrate_monado(root):
    old = root / 'monado-data/party-dps'
    for path in list(files(root, old)):
        if path.parent == old and monado_state_name(path.name):
            move_file(root, path, root / 'xeno' / path.name)
    empty_dirs(root, old)


def cache_name(relative):
    parts = relative.parts
    if len(parts) == 1:
        return parts[0] in ('objects.rsp', 'xc1de_stub.cpp', 'xc1de_rt.bridge.def', 'xc1de_rt.bridge.lib',
            'boot.sha256', 'loader.json', 'payload.json', 'xc1de_boot.candidate.exe') or bool(re.fullmatch(r'c_[0-9a-f]{4}\.(cpp|o)', parts[0]))
    if parts[0] == 'payload-candidate':
        return (len(parts) == 2 and parts[1] in ('xeno-combat-tools.dll', 'xeno_payload_build.h', 'xeno_payload.lib', 'xeno-combat-tools.pending.dll')) or parts[1] in ('zig-global', 'zig-local')
    if re.fullmatch(r'native-[0-9a-f]{16}', parts[0]):
        return (len(parts) == 2 and parts[1] in ('complete.json', 'compiled.json', 'compiled.json.tmp', 'lift.json', 'sites-main.txt')) or (len(parts) == 3 and parts[1] == 'lift' and bool(re.fullmatch(r'(?:c_[0-9a-f]{4}|module_main)\.(?:cpp|o)|funcs\.h', parts[2])))
    return False


def cleanup(root, target):
    # Called only after stock restoration and target ownership validation.
    logs = ['xeno.ini', 'xeno-loader-status.tsv', 'monado-dps-trace.tsv', 'xeno-art-debug.tsv']
    logs += ['xeno-dps.ini', 'xeno-dps-status.tsv'] if target == 'recomp' else ['monado-dps.ini', 'monado-dps-status.tsv']
    for name in logs:
        safe(root, root / name).unlink(missing_ok=True)
    if target == 'recomp':
        engine = root / 'app/engine'
        for folder in (engine / 'third_party/nxrt', engine / 'third_party/bcdec', engine / 'third_party/monado'):
            empty_dirs(root, folder)
        try:
            (engine / 'third_party').rmdir()
        except OSError:
            pass
        bytecode = engine / '__pycache__'
        for path in list(files(root, bytecode)):
            if re.fullmatch(r'xeno_(?:dps_port|dps_signatures|dll|dll_build|hook_build)\.cpython-[0-9]+(?:\.opt-[0-9])?\.pyc', path.name):
                path.unlink()
        empty_dirs(root, bytecode)
        cache = root / 'build/xeno-dps'
        for path in list(files(root, cache)):
            if cache_name(path.relative_to(cache)):
                path.unlink()
        empty_dirs(root, cache)
        for folder in (root / 'xeno/backup', root / 'work/xeno-dps-xc1de-backup'):
            for name in ('xc1de_setup.py', 'xc1de_boot.exe', 'install-manifest.json'):
                safe(root, folder / name).unlink(missing_ok=True)
            empty_dirs(root, folder)
        # Failed transaction snapshots have an exact ownership manifest.
        import json
        for parent in (root / 'xeno/rollback', root / 'work/xeno-dll-transition'):
            safe(root, parent)
            if parent.exists():
                for snapshot in parent.iterdir():
                    manifest = safe(root, snapshot / 'manifest.json')
                    if not snapshot.is_dir() or not manifest.is_file():
                        continue
                    record = json.loads(manifest.read_text())
                    for relative, expected in record.items():
                        path = safe(snapshot, snapshot / relative)
                        if expected and path.is_file() and hashlib.sha256(path.read_bytes()).hexdigest() == expected:
                            path.unlink()
                    # Do not discard recovery metadata if unknown/edited files remain.
                    if not any(p != manifest for p in files(root, snapshot)):
                        manifest.unlink()
                    empty_dirs(root, snapshot)
            empty_dirs(root, parent)
    else:
        profiles = root / 'monado-data/profiles'
        for path in list(files(root, profiles)):
            if path.name not in ('.cheats_enabled.tsv', '.disabled.txt') or path.parent.name != 'mods':
                continue
            data = path.read_bytes()
            bom = b'\xef\xbb\xbf' if data.startswith(b'\xef\xbb\xbf') else b''
            body = data[len(bom):]
            lines = body.splitlines(keepends=True)
            def retain(line):
                name = line.rstrip(b'\r\n').split(b'\t', 1)[0]
                return name not in (b'Party DPS', b'Xeno Combat Tools') or (path.parent / name.decode('ascii')).exists()
            kept = [line for line in lines if retain(line)]
            if kept != lines:
                path.write_bytes(bom + b''.join(kept))
        for folder in (root / 'xeno', root / 'monado-data/party-dps'):
            for path in list(files(root, folder)):
                if path.parent == folder and monado_state_name(path.name):
                    # Hash-bearing old backups must agree with their filenames.
                    match = re.fullmatch(r'(?:xcde|dll)\.previous\.([0-9a-fA-F]{64})\.(?:exe|dll)', path.name)
                    if not match or hashlib.sha256(path.read_bytes()).hexdigest().lower() == match[1].lower():
                        path.unlink()
            empty_dirs(root, folder)
    empty_dirs(root, root / 'xeno')
    # Remove the old generic parent only if completely empty.
    if (root / 'work').is_dir():
        try:
            safe(root, root / 'work').rmdir()
        except OSError:
            pass


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--install', type=Path, required=True)
    parser.add_argument('--target', choices=('recomp', 'monado'), required=True)
    parser.add_argument('--action', choices=('settings', 'migrate', 'cleanup', 'defaults'), required=True)
    parser.add_argument('--profile')
    args = parser.parse_args()
    root = args.install.resolve(strict=True)
    if args.action == 'migrate':
        migrate_monado(root)
    elif args.action == 'settings':
        settings(root, args.target)
    elif args.action == 'defaults':
        monado_defaults(root, args.profile)
    else:
        cleanup(root, args.target)
