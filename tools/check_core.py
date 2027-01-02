# SPDX-License-Identifier: GPL-3.0-or-later
"""Run asset-free production-subject Windows regressions with assertions enabled."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--zig', type=Path, required=True)
    args = parser.parse_args()
    zig = args.zig.resolve(strict=True)
    destination = ROOT / 'obj/core-checks'
    destination.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    env.setdefault('ZIG_GLOBAL_CACHE_DIR', str(ROOT / 'zig-global'))
    env['ZIG_LOCAL_CACHE_DIR'] = str(destination / 'zig-local')
    cases = [
        ('game-window', 'game-window-check', False),
        ('overlay-layout', 'overlay-layout-check', False),
        ('dps', 'dps-check', False),
        ('recomp-payload', 'xc1de-payload-check', False),
        ('monado-dot', 'dot-check', False),
        ('recomp-dot', 'dot-check', True),
        ('monado-hooks', 'hooks-check', False),
        ('recomp-hooks', 'hooks-check', True),
    ]
    with tempfile.TemporaryDirectory(prefix='fixture-', dir=destination) as directory:
        fixture = Path(directory)
        for name, source, recomp in cases:
            executable = destination / (name + '.exe')
            subprocess.run([
                str(zig), 'c++', '-target', 'x86_64-windows-gnu', '-std=c++20',
                '-O1', '-UNDEBUG', '-fno-exceptions', '-fno-rtti',
                '-I' + str(ROOT / 'src/third_party/nxrecomp/include'),
                '-I' + str(ROOT / 'src/third_party'),
                *(['-DXENO_DPS_XC1DE'] if recomp else []),
                str(ROOT / 'tests' / (source + '.cpp')), '-luser32', '-lgdi32',
                '-o', str(executable),
            ], cwd=ROOT, env=env, check=True)
            subprocess.run([str(executable)], cwd=fixture, env=env, check=True)
        subprocess.run([
            sys.executable, '-B', str(ROOT / 'tests/dot-trace-check.py'),
            str(fixture / 'dot-fixture-1.jsonl'), str(fixture / 'dot-fixture-2.jsonl'),
        ], cwd=ROOT, env=env, check=True)
    print('PASS: asset-free gameplay regressions and both actual DoT serializers', flush=True)


if __name__ == '__main__':
    main()
