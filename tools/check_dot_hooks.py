# SPDX-License-Identifier: GPL-3.0-or-later
"""Lift and compile DoT sites for both local targets without installing."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
from xeno_dps_signatures import verify_main
from xeno_hook_build import declarations, file_hash, prepare_sites


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--install', type=Path, required=True)
    parser.add_argument('--monado-package', type=Path, required=True)
    parser.add_argument('--monado-install', type=Path, required=True)
    parser.add_argument('--target', choices=('Monado', 'Recomp'), help=argparse.SUPPRESS)
    args = parser.parse_args()
    install = args.install.resolve(strict=True)
    package = args.monado_package.resolve(strict=True)
    monado = args.monado_install.resolve(strict=True)
    output = ROOT / 'obj/dot-hook-checks'
    env = os.environ.copy()
    env['ZIG_GLOBAL_CACHE_DIR'] = str(ROOT / 'zig-global')
    env['ZIG_LOCAL_CACHE_DIR'] = str(output / 'zig-local')
    if args.target is None:
        for target, python in (('Recomp', install / 'app/tools/python/python.exe'),
                               ('Monado', package / '.local/xcde-baseline/tools/python/python.exe')):
            subprocess.run([str(python), '-B', str(Path(__file__).resolve()), '--install', str(install),
                            '--monado-package', str(package), '--monado-install', str(monado), '--target', target],
                           cwd=ROOT, env=env, check=True)
        combined = {target: json.loads((output / target / 'validated.json').read_text())
                    for target in ('Recomp', 'Monado')}
        (output / 'validated.json').write_text(json.dumps(combined, indent=2) + '\n')
        print('PASS: native DoT compilation for both targets; no game installation changed', flush=True)
        return
    receipt = {}
    for target, game, folder, baseline, sites in (
        ('Recomp', 'xc1dens2', install, install / 'app', install / 'app/xc1de/sites/sites-main.txt'),
        ('Monado', 'xc2ns2', monado, package / '.local/xcde-baseline', package / 'config/sites-main.txt'),
    ):
        if target != args.target:
            continue
        main_nso = folder / 'exefs/main'
        verify_main(main_nso)
        original = main_nso
        patched = folder / 'build/exefs-patched'
        if target == 'Recomp' and (patched / 'm3_state.json').is_file() and json.loads((patched / 'm3_state.json').read_text()).get('active'):
            sys.path.insert(0, str(ROOT / 'installer/xc1de'))
            from xeno_dps_port import damage_overrides
            main_nso = patched / 'main'
            verify_main(main_nso, damage_overrides)
        work = output / target
        lift, sources = prepare_sites(main_nso, folder / 'build/lift/main', sites, work, target, game)
        include = baseline / 'third_party/nxrecomp/recomp/include'
        zig = baseline / 'tools/build/zig/zig.exe'
        flags = [str(zig), 'c++', '-target', 'x86_64-windows-gnu', '-std=c++20', '-O1', '-w',
                 '-fno-exceptions', '-fno-rtti', '-fno-strict-aliasing', '-ffp-contract=off',
                 '-fno-math-errno', '-fno-threadsafe-statics', '-DNX_INLINE_INDIRECT',
                 '-I' + str(include), '-I' + str(lift)]
        def compile_shard(source):
            obj = source.with_suffix('.o')
            subprocess.run(flags + ['-c', str(source), '-o', str(obj)], cwd=ROOT, env=env, check=True)
            return obj
        with ThreadPoolExecutor(max_workers=3) as executor:
            objects = list(executor.map(compile_shard, sources.values()))
        receipt[target] = {'sites': len(declarations(target)), 'main': file_hash(main_nso), 'original_main': file_hash(original),
                           'objects': {obj.name: file_hash(obj) for obj in objects}}
        print(f'PASS: {target} native sites lifted and {len(objects)} changed shards compiled', flush=True)
    output.mkdir(parents=True, exist_ok=True)
    (output / args.target / 'validated.json').write_text(json.dumps(receipt[args.target], indent=2) + '\n')


if __name__ == '__main__':
    main()
