# SPDX-License-Identifier: GPL-3.0-or-later
"""Build both Windows release payloads without any game files."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
from xeno_dll_build import build_dll
from xeno_dll import DLL_NAME, loader_fingerprint, site_contract, validate_prebuilt
from xeno_hook_build import file_hash


def source_fingerprint():
    sources = sorted(path for path in (ROOT / 'src').rglob('*') if path.suffix in ('.cpp', '.h', '.def', '.json', '.py'))
    return hashlib.sha256(json.dumps({p.relative_to(ROOT).as_posix(): file_hash(p) for p in sources}, sort_keys=True).encode()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--zig', type=Path, required=True)
    parser.add_argument('--version', required=True)
    parser.add_argument('--output', type=Path, default=ROOT / 'stage/release')
    args = parser.parse_args()
    if not re.fullmatch(r'(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)', args.version):
        parser.error('--version must use MAJOR.MINOR.PATCH')
    if args.version != (ROOT / 'VERSION').read_text(encoding='utf-8').strip():
        parser.error('--version must match VERSION')
    zig = args.zig.resolve(strict=True)
    include = ROOT / 'src/third_party/nxrecomp/include'
    compiler = subprocess.check_output([str(zig), 'version'], text=True).strip()
    source = source_fingerprint()
    for target in ('Monado', 'Recomp'):
        directory = args.output / target
        dll = directory / DLL_NAME
        identity = build_dll(target, zig, include, dll, build_directory=ROOT / 'obj/release' / target)
        record = {'format': 1, 'target': target, 'architecture': 'windows-x64', 'version': args.version,
                  'sha256': file_hash(dll), 'loader': loader_fingerprint(target, include),
                  'context': file_hash(include / 'nxrecomp/ctx.h'), 'sites': site_contract(target),
                  'build': identity, 'source': source, 'compiler': 'Zig ' + compiler}
        (directory / 'manifest.json').write_text(json.dumps(record, indent=2) + '\n', encoding='utf-8')
        validate_prebuilt(target, directory, include)
    if os.name == 'nt':
        # Exercise both production DLL interfaces without starting either game.
        query = ROOT / 'obj/release/query.exe'
        env = os.environ.copy()
        env.setdefault('ZIG_GLOBAL_CACHE_DIR', str(ROOT / 'obj/release/query-global'))
        env['ZIG_LOCAL_CACHE_DIR'] = str(ROOT / 'obj/release/query-local')
        subprocess.run([str(zig), 'c++', '-target', 'x86_64-windows-gnu', '-std=c++20', '-O1', '-fno-exceptions', '-fno-rtti',
                        '-I' + str(include), str(ROOT / 'tests/dll-query-check.cpp'), '-o', str(query)], check=True, env=env)
        for target in ('Monado', 'Recomp'):
            subprocess.run([str(query), str((args.output / target / DLL_NAME).resolve()), target], check=True)
    print('Both release DLLs built and checked: ' + str(args.output), flush=True)


if __name__ == '__main__':
    main()
