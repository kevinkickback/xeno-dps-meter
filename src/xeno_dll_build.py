# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the independently replaceable mod DLL and identify its loader contract."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from xeno_hook_build import file_hash, runtime_exports
from xeno_dll import site_contract, contract_header, loader_fingerprint, install_dll

ROOT = Path(__file__).resolve().parent
DLL_NAME = 'xeno-combat-tools.dll'
PIN_NAME = DLL_NAME + '.sha256'


def build_dll(target, zig, include, output, build_directory=None):
    loader_fingerprint(target, include) # Check ABI/contract inputs before compiling.
    body = ROOT / ('xeno_dps_meter.cpp' if (ROOT / 'xeno_dps_meter.cpp').is_file() else 'xeno_dps.cpp')
    files = [body, ROOT / 'xeno_overlay_layout.h', ROOT / 'xeno_game_window.h', ROOT / 'xeno_payload.cpp', ROOT / 'xeno_hooks.h', ROOT / 'xeno_mod_api.h',
        ROOT / 'xeno_dot_model.h', ROOT / 'xeno_dot_capture.h', ROOT / 'xeno_dot_trace.h', ROOT / 'xeno_dot_runtime.h',
        ROOT / 'xeno_hook_contract.h', ROOT / 'xeno_hook_sites.def', ROOT / 'third_party/bcdec/bcdec.h',
        ROOT / 'third_party/monado/key_prompts.h',
        *sorted((ROOT / 'third_party/nxrt').glob('*.h')), ROOT / 'third_party/nxrt/hooks.cpp', include / 'nxrecomp/ctx.h']
    identity = hashlib.sha256(json.dumps({'target': target, 'sources': [file_hash(p) for p in files]}, sort_keys=True).encode()).hexdigest()
    output.parent.mkdir(parents=True, exist_ok=True)
    build_directory = build_directory or output.parent
    build_directory.mkdir(parents=True, exist_ok=True)
    prompt_header = None
    if target == 'Monado':
        prompt_header = monado_prompts(build_directory)
        identity = hashlib.sha256((identity + file_hash(prompt_header)).encode()).hexdigest()
    build_header = build_directory / 'xeno_payload_build.h'
    build_header.write_text(f'#define XENO_PAYLOAD_ID "{identity}"\n')
    pending = output.with_name(output.stem + '.pending.dll')
    env = os.environ.copy()
    env.setdefault('ZIG_GLOBAL_CACHE_DIR', str(build_directory / 'zig-global'))
    env['ZIG_LOCAL_CACHE_DIR'] = str(build_directory / 'zig-local')
    command = [str(zig), 'c++', '-target', 'x86_64-windows-gnu', '-std=c++20', '-O1', '-shared',
        '-fno-exceptions', '-fno-rtti', '-Wl,--strip-debug',
        '-I' + str(include), '-I' + str(ROOT / 'third_party'), '-include', str(build_header)]
    if target == 'Recomp': command.append('-DXENO_DPS_XC1DE')
    if prompt_header: command += ['-include', str(prompt_header)]
    subprocess.run(command + [str(ROOT / 'xeno_payload.cpp'), '-luser32', '-lgdi32', '-o', str(pending)],
                   check=True, env=env)
    if set(runtime_exports(pending)) != {'XenoCombatQueryV1'}:
        raise ValueError('The payload DLL must expose only its versioned query entry point.')
    os.replace(pending, output)
    print(f'Built {target} DLL: {output}', flush=True)
    return identity


def monado_prompts(destination):
    """Embed Monado's own vector badges, without launch-time atlas compression."""
    import importlib.util
    painter = ROOT / 'third_party/monado/prompts.py'
    header = destination / 'xeno_monado_prompts.h'
    identity = hashlib.sha256(painter.read_bytes() + b'96-premultiplied-v1').hexdigest()
    if header.is_file() and header.read_text().startswith('// ' + identity + '\n'):
        return header
    spec = importlib.util.spec_from_file_location('monado_prompts', painter)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    lines = ['// ' + identity, '#define XENO_MONADO_PROMPT_PIXELS 1',
             'constexpr unsigned XenoMonadoPrompts[16][96*96] = {']
    for style, faces in [('xbox', ['A', 'B', 'X', 'Y']),
                         ('playstation', ['@cross', '@circle', '@square', '@triangle'])]:
        for label in faces + ['@left', '@up', '@down', '@right']:
            pixels = module.icon(style, label, 96, 96)
            values = [(a << 24) | (r*a//255 << 16) | (g*a//255 << 8) | b*a//255 for r,g,b,a in pixels]
            lines.append('{' + ','.join(hex(p) for p in values) + '},')
    lines.append('};')
    header.write_text('\n'.join(lines) + '\n')
    return header


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--target', choices=('Monado', 'Recomp'), required=True)
    parser.add_argument('--zig', type=Path, required=True)
    parser.add_argument('--include', type=Path, required=True)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--fingerprint-only', action='store_true')
    parser.add_argument('--write-contract', action='store_true')
    args = parser.parse_args()
    if args.write_contract:
        (ROOT / 'xeno_hook_contract.h').write_text(contract_header())
    elif args.fingerprint_only:
        print(loader_fingerprint(args.target, args.include))
    else:
        if not args.output: parser.error('--output is required')
        build_dll(args.target, args.zig, args.include, args.output)
