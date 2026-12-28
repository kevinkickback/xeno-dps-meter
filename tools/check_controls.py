# SPDX-License-Identifier: GPL-3.0-or-later
"""Run local control diagnostics with assertions enabled against an XC1DE setup."""
import argparse
import os
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--install', type=Path, required=True)
    args = parser.parse_args()
    install = args.install.resolve(strict=True)
    root = Path(__file__).resolve().parents[1]
    zig = install / 'app/tools/build/zig/zig.exe'
    include = install / 'app/third_party/nxrecomp/recomp/include'
    if not zig.is_file() or not include.is_dir():
        parser.error('Use a completed XC1DE installation.')
    destination = root / 'obj/control-checks'
    destination.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    env['ZIG_GLOBAL_CACHE_DIR'] = str(root / 'zig-global')
    env['ZIG_LOCAL_CACHE_DIR'] = str(root / 'zig-local')
    for name in ('dps-check', 'xc1de-payload-check', 'arts-glyph-check'):
        executable = destination / (name + '.exe')
        subprocess.run([str(zig), 'c++', '-target', 'x86_64-windows-gnu', '-std=c++20',
                        '-O1', '-UNDEBUG', '-fno-exceptions', '-fno-rtti', '-I' + str(include),
                        str(root / 'tests' / (name + '.cpp')), '-luser32', '-lgdi32', '-o', str(executable)],
                       cwd=root, env=env, check=True)
        command = [str(executable)]
        subprocess.run(command, cwd=install, check=True)
    print('PASS: all three direct-branch control checks ran with assertions explicitly enabled', flush=True)


if __name__ == '__main__':
    main()
