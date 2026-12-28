# SPDX-License-Identifier: GPL-3.0-or-later
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
from xeno_dll_build import build_dll
def main():
    p = argparse.ArgumentParser(); p.add_argument('--install', type=Path, required=True); a = p.parse_args()
    dest = ROOT / 'obj/dll-checks'; dest.mkdir(parents=True, exist_ok=True)
    zig = a.install / 'app/tools/build/zig/zig.exe'; inc = a.install / 'app/third_party/nxrecomp/recomp/include'
    env = os.environ.copy(); env['ZIG_GLOBAL_CACHE_DIR'] = str(ROOT / 'zig-global'); env['ZIG_LOCAL_CACHE_DIR'] = str(ROOT / 'zig-local')
    base = [str(zig), 'c++', '-target', 'x86_64-windows-gnu', '-std=c++20', '-O1', '-UNDEBUG', '-I' + str(inc)]
    def run(cmd): subprocess.run(list(map(str, cmd)), check=True, cwd=ROOT, env=env)
    for value in (1, 2):
        run(base + ['-shared', f'-DFIXTURE_VALUE={value}', ROOT / 'tests/dll-fixture.cpp', '-o', dest / f'fixture-{value}.dll'])
    run(base + ['-shared', '-DFIXTURE_BAD', ROOT / 'tests/dll-fixture.cpp', '-o', dest / 'bad.dll'])
    for flag in ('BAD_POINTER', 'BAD_CALLBACK'):
        run(base + ['-shared', '-DFIXTURE_' + flag, ROOT / 'tests/dll-fixture.cpp', '-o', dest / (flag + '.dll')])
    for dll in dest.glob('*.dll'):
        Path(str(dll) + '.sha256').write_text(hashlib.sha256(dll.read_bytes()).hexdigest() + '\n')
    host = dest / 'host.exe'
    run(base + [ROOT / 'tests/dll-loader-check.cpp', '-o', host])
    before = hashlib.sha256(host.read_bytes()).hexdigest()
    live = dest / 'xeno-combat-tools.dll'
    for value in (1, 2):
        shutil.copy2(dest / f'fixture-{value}.dll', live)
        Path(str(live) + '.sha256').write_text(hashlib.sha256(live.read_bytes()).hexdigest() + '\n')
        run([host, live, dest / 'bad.dll', value, dest / 'BAD_POINTER.dll', dest / 'BAD_CALLBACK.dll'])
        assert hashlib.sha256(host.read_bytes()).hexdigest() == before
    run(base + [ROOT / 'tests/dll-query-check.cpp', '-o', dest / 'query.exe'])
    for target in ('Monado', 'Recomp'):
        output = ROOT / 'stage' / target.lower() / 'xeno-combat-tools.dll'
        build_dll(target, zig, inc, output)
        run([dest / 'query.exe', output, target])
    print('PASS: replacement DLL behavior changed with byte-identical host EXE; both production payload ABIs passed')
if __name__ == '__main__': main()
