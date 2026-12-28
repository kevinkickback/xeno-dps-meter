# SPDX-License-Identifier: GPL-3.0-or-later
"""Validate the loader contract and stage a target-specific release DLL."""
from pathlib import Path
import argparse
import json
import os
import shutil
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from xeno_hook_build import declarations, file_hash, runtime_exports
import hashlib

ROOT = Path(__file__).resolve().parent
DLL_NAME = 'xeno-combat-tools.dll'
PIN_NAME = DLL_NAME + '.sha256'


def site_contract(target):
    words = json.loads((ROOT / 'xeno_hook_words.json').read_text())
    sites = [(kind, hex(address), words[hex(address)]) for kind, address, _ in declarations(target)]
    return hashlib.sha256(json.dumps(sites, separators=(',', ':')).encode()).hexdigest()


def contract_header():
    return '// SPDX-License-Identifier: GPL-3.0-or-later\n#pragma once\n' + ''.join(
        f'constexpr char Xeno{target}Contract[] = "{site_contract(target)}";\n' for target in ('Monado', 'Recomp'))


def loader_fingerprint(target, include):
    if (ROOT / 'xeno_hook_contract.h').read_text() != contract_header():
        raise ValueError('Hook contract header is stale; regenerate it before building.')
    inputs = {p.name: file_hash(p) for p in (ROOT / 'xeno_loader.cpp', ROOT / 'xeno_mod_api.h',
        ROOT / 'xeno_hook_contract.h', include / 'nxrecomp/ctx.h')}
    return hashlib.sha256(json.dumps({'target': target, 'inputs': inputs}, sort_keys=True).encode()).hexdigest()


def install_dll(candidate, install, previous_hash=None):
    target = install / DLL_NAME
    pin = install / PIN_NAME
    if target.is_symlink() or pin.is_symlink():
        raise ValueError('Redirected DLL/checksum paths are not allowed.')
    if target.exists() and (previous_hash is None or file_hash(target).lower() != previous_hash.lower()):
        raise ValueError('The existing DLL is not recorded as ours; refusing to replace it.')
    if pin.exists() and (previous_hash is None or pin.read_text().strip().lower() != previous_hash.lower()):
        raise ValueError('The existing checksum is not recorded as ours; refusing to replace it.')
    pending = target.with_name(target.name + '.install.tmp')
    shutil.copy2(candidate, pending)
    if file_hash(pending) != file_hash(candidate):
        raise ValueError('The staged mod DLL checksum does not match.')
    os.replace(pending, target)
    pin_pending = pin.with_name(pin.name + '.install.tmp')
    pin_pending.write_text(file_hash(candidate) + '\n', encoding='ascii')
    os.replace(pin_pending, pin)


def validate_prebuilt(target, directory, include):
    """Validate package integrity and the installed game's exact context interface."""
    if target not in ('Monado', 'Recomp'):
        raise ValueError('Unknown prebuilt DLL target.')
    manifest = directory / 'manifest.json'
    dll = directory / DLL_NAME
    if manifest.is_symlink() or dll.is_symlink() or not manifest.is_file() or not dll.is_file():
        raise ValueError(f'The {target} prebuilt DLL or manifest is missing. Extract the complete release ZIP again.')
    record = json.loads(manifest.read_text(encoding='utf-8'))
    expected = {'format': 1, 'target': target, 'architecture': 'windows-x64',
                'loader': loader_fingerprint(target, include),
                'context': file_hash(include / 'nxrecomp/ctx.h'), 'sites': site_contract(target)}
    if not isinstance(record, dict) or any(record.get(key) != value for key, value in expected.items()):
        raise ValueError(f'The {target} prebuilt DLL does not match this loader/game interface. Use a compatible release.')
    if record.get('sha256') != file_hash(dll):
        raise ValueError(f'The {target} prebuilt DLL checksum does not match. Extract the release ZIP again.')
    if set(runtime_exports(dll)) != {'XenoCombatQueryV1'}:
        raise ValueError('The prebuilt DLL has unexpected exports.')
    return dll


def prepare_dll(target, zig, include, output, build_directory=None):
    package = ROOT.parents[1] if ROOT.name == 'runtime' else ROOT.parent
    payloads = package / 'installer/payloads'
    if payloads.exists() or not (ROOT / 'xeno_payload.cpp').is_file():
        source = validate_prebuilt(target, payloads / target, include)
        output.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, output)
        if file_hash(output) != file_hash(source):
            raise ValueError('The staged prebuilt DLL checksum does not match.')
        print(f'Using verified prebuilt {target} DLL; compilation skipped.', flush=True)
    else:
        # Source checkouts retain the developer build path. Release packages
        # never silently fall back to compiling a missing/corrupt payload.
        from xeno_dll_build import build_dll
        build_dll(target, zig, include, output, build_directory=build_directory)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--target', choices=('Monado', 'Recomp'), required=True)
    parser.add_argument('--include', type=Path, required=True)
    parser.add_argument('--zig', type=Path)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--fingerprint-only', action='store_true')
    args = parser.parse_args()
    if args.fingerprint_only:
        print(loader_fingerprint(args.target, args.include))
    else:
        if not args.output: parser.error('--output is required')
        prepare_dll(args.target, args.zig, args.include, args.output)
