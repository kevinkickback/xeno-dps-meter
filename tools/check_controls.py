# SPDX-License-Identifier: GPL-3.0-or-later
"""Run local control diagnostics with assertions enabled against an XC1DE setup."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import shutil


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
    # A clean game install has no mod-generated prompt files. Prepare local
    # test fixtures instead of installing assets or writing logs into the game.
    fixture = destination / 'fixture'
    engine = fixture / 'app/engine'
    engine.mkdir(parents=True, exist_ok=True)
    for name in ('nxrt.ini', 'controls.ini'):
        source = install / name
        if source.is_file(): shutil.copy2(source, fixture / name)
    # Extraction loads the game's runtime and FFmpeg dependencies. Keep those
    # handles in a short-lived process so tests cannot block install/removal.
    subprocess.run([sys.executable, '-B', '-c',
                    'import sys; from pathlib import Path; sys.path.insert(0,sys.argv[1]); '
                    'from deploy import prepare_prompt_art; '
                    'prepare_prompt_art(Path(sys.argv[2]),Path(sys.argv[3]))',
                    str(root / 'installer/xc1de'), str(install), str(engine)], check=True)
    # Original Switch glyphs have transparent letters; test the unmodified
    # atlas as well as recomp's runtime-specific prompt assets.
    original = fixture / 'romfs/menu/image/icon_button.wilay'
    original.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(install / 'romfs/menu/image/icon_button.wilay', original)
    env = os.environ.copy()
    env['ZIG_GLOBAL_CACHE_DIR'] = str(root / 'zig-global')
    env['ZIG_LOCAL_CACHE_DIR'] = str(root / 'zig-local')
    sys.path.insert(0, str(root / 'src'))
    from xeno_dll_build import monado_prompts
    prompts = monado_prompts(destination)
    import importlib.util
    spec = importlib.util.spec_from_file_location('native_keyboard_painter',root / 'src/third_party/monado/prompts.py')
    painter = importlib.util.module_from_spec(spec); spec.loader.exec_module(painter)
    with (engine / 'xeno_keyboard_reference.rgba').open('wb') as reference:
        for label in ('SPACE','E','@mouse1','@wheelup','@up','CTRL','7','@mouse2','@mouse3','Z','C','G'):
            reference.write(bytes(c for p in painter.icon('keyboard',label,96,96) for c in p))
    for name in ('game-window-check', 'overlay-layout-check', 'dps-check', 'dot-check', 'dot-recomp-check', 'dps-preview', 'overlay-preview', 'xc1de-payload-check', 'arts-glyph-check', 'monado-glyph-check', 'keyboard-glyph-check', 'keyboard-recomp-check', 'hooks-check', 'hooks-recomp-check'):
        executable = destination / (name + '.exe')
        source = {'hooks-recomp-check':'hooks-check','keyboard-recomp-check':'keyboard-glyph-check','dot-recomp-check':'dot-check'}.get(name,name)
        subprocess.run([str(zig), 'c++', '-target', 'x86_64-windows-gnu', '-std=c++20',
                        '-O1', '-UNDEBUG', '-fno-exceptions', '-fno-rtti', '-I' + str(include),
                        '-I' + str(root / 'src/third_party'), *(['-include', str(prompts)] if name == 'monado-glyph-check' else []),
                        *(['-DXENO_DPS_XC1DE'] if name in ('hooks-recomp-check','keyboard-recomp-check','dot-recomp-check') else []),
                        str(root / 'tests' / (source + '.cpp')), '-luser32', '-lgdi32', '-o', str(executable)],
                       cwd=root, env=env, check=True)
        subprocess.run([str(executable)], cwd=fixture, check=True)
    subprocess.run([str(install / 'app/tools/python/python.exe'), '-B', str(root / 'tools/check_hook_build.py'), '--install', str(install)],
                   cwd=root, env=env, check=True)
    subprocess.run([str(install / 'app/tools/python/python.exe'), '-B', str(root / 'tests/dot-trace-check.py'),
                    str(fixture / 'dot-fixture-1.jsonl'), str(fixture / 'dot-fixture-2.jsonl')], cwd=root, env=env, check=True)
    print('PASS: control, native glyph and payload hook checks ran with assertions explicitly enabled', flush=True)


if __name__ == '__main__':
    main()
