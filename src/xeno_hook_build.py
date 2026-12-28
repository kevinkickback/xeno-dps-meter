# SPDX-License-Identifier: GPL-3.0-or-later
"""Declare native hook sites through nxrecomp; never edit lifted C++ text."""
from pathlib import Path
import hashlib
import json
import re
import subprocess
import sys
import struct

SITE = re.compile(r'XENO_SITE\((Entry|Inline), (0x[0-9a-f]+), (\w+), (Both|Monado|Recomp)\)')
ROOT = Path(__file__).resolve().parent


def declarations(target):
    if target not in ('Monado', 'Recomp'):
        raise ValueError('Choose the Monado or Recomp hook target.')
    result = []
    for line in (ROOT / 'xeno_hook_sites.def').read_text().splitlines():
        if not line.strip() or line.lstrip().startswith('//'):
            continue
        match = SITE.fullmatch(line)
        if not match:
            raise ValueError(f'Invalid native hook declaration: {line}')
        kind, address, callback, platform = match.groups()
        if platform in ('Both', target):
            result.append(('entryhook' if kind == 'Entry' else 'inline', int(address, 16), callback))
    if not result or len({address for _, address, _ in result}) != len(result):
        raise ValueError('Native hooks must have unique, nonempty addresses.')
    return result


def file_hash(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def runtime_exports(path):
    """Read names and DATA attributes without loading the runtime DLL."""
    data = path.read_bytes()
    u16 = lambda at: struct.unpack_from('<H', data, at)[0]
    u32 = lambda at: struct.unpack_from('<I', data, at)[0]
    pe = u32(60)
    if data[:2] != b'MZ' or data[pe:pe + 4] != b'PE\0\0' or u16(pe + 4) != 0x8664:
        raise ValueError('Expected a Windows x64 runtime DLL.')
    opt = pe + 24
    if u16(opt) != 0x20b:
        raise ValueError('Expected PE32+ runtime exports.')
    table = opt + u16(pe + 20)
    sections = [(u32(at + 12), max(u32(at + 8), u32(at + 16)), u32(at + 20), u32(at + 36))
                for at in range(table, table + 40 * u16(pe + 6), 40)]
    def offset(rva):
        for address, size, raw, flags in sections:
            if address <= rva < address + size:
                return raw + rva - address, flags
        raise ValueError(f'Unmapped runtime export RVA {rva:x}')
    exp = offset(u32(opt + 112))[0]
    functions = offset(u32(exp + 28))[0]
    names = offset(u32(exp + 32))[0]
    ordinals = offset(u32(exp + 36))[0]
    result = {}
    for i in range(u32(exp + 24)):
        at = offset(u32(names + i * 4))[0]
        name = data[at:data.index(0, at)].decode('ascii')
        _, flags = offset(u32(functions + u16(ordinals + i * 2) * 4))
        result[name] = not (flags & 0x20)
    return result


def bridge_import_library(runtime, zig, work):
    exports = runtime_exports(runtime)
    callouts = {'nx_site_inline', 'nx_site_midhook', 'nx_hook_entry'}
    if not callouts <= exports.keys():
        raise ValueError('Runtime is missing the native hook dispatch ABI.')
    work.mkdir(parents=True, exist_ok=True)
    definition = work / (runtime.stem + '.bridge.def')
    library = definition.with_suffix('.lib')
    text = 'LIBRARY ' + runtime.name + '\nEXPORTS\n' + ''.join(
        name + (' DATA' if is_data else '') + '\n' for name, is_data in sorted(exports.items()) if name not in callouts)
    if not library.is_file() or not definition.is_file() or definition.read_text() != text:
        definition.write_text(text)
        subprocess.run([str(zig), 'dlltool', '-m', 'i386:x86-64', '-D', runtime.name,
                        '-d', str(definition), '-l', str(library)], check=True)
    return library


def prepare_sites(main, stock_lift, stock_sites, work, target, game):
    from nxrecomp.nso import nso_info
    import nxrecomp.program
    hooks = declarations(target)
    image = nso_info(main.read_bytes())['segments'][0]['data']
    expected = json.loads((ROOT / 'xeno_hook_words.json').read_text())
    for _, address, _ in hooks:
        offset = address - 0x7100000000
        if image[offset:offset + 4].hex() != expected[hex(address)]:
            raise ValueError(f'Native hook instruction conflict at {address:#x}')
    stock = stock_sites.read_text(encoding='utf-8') if stock_sites.is_file() else ''
    merged = stock + '\n# Xeno Combat Tools: declarative native hook sites\n'
    merged += ''.join(f'{kind} {address:x}\n' for kind, address, _ in hooks)
    lifter_root = Path(nxrecomp.program.__file__).parent
    generator_files = sorted(lifter_root.rglob('*.py')) + sorted((lifter_root.parent / 'games' / game).rglob('*.py'))
    identity = {'main': file_hash(main), 'sites': merged, 'game': game,
                'lifter': {str(p.relative_to(lifter_root.parent)): file_hash(p) for p in generator_files}}
    key = hashlib.sha256(json.dumps(identity, sort_keys=True).encode()).hexdigest()
    stage = work / ('native-' + key[:16])
    lift = stage / 'lift'
    complete = stage / 'complete.json'
    previous = json.loads(complete.read_text()) if complete.is_file() else {}
    output_files = previous.get('outputs', {})
    intact = bool(output_files) and all((lift / name).is_file() and file_hash(lift / name) == digest
                                       for name, digest in output_files.items())
    if previous.get('inputs') != identity or not intact:
        stage.mkdir(parents=True, exist_ok=True)
        sitefile = stage / 'sites-main.txt'
        sitefile.write_text(merged, encoding='ascii')
        spec = {'kind': 'nso', 'path': str(main), 'base': 0x7100000000, 'name': 'main',
                'game': game, 'patches': None, 'sites': str(sitefile), 'census': None,
                'counters': None, 'fps_sites': None, 'index': None}
        request = stage / 'lift.json'
        request.write_text(json.dumps(spec))
        script = ('import json,sys; from nxrecomp.program import lift_module; '
                  'lift_module(json.load(open(sys.argv[1])),sys.argv[2],jobs=3,bucket=0x40000)')
        print(f'Native hooks: lifting main with {len(hooks)} declared sites ({target})', flush=True)
        subprocess.run([sys.executable, '-u', '-B', '-c', script, str(request), str(lift)], check=True)
        validate_sites(lift, hooks)
        complete.write_text(json.dumps({'inputs': identity, 'outputs': {
            p.name: file_hash(p) for p in sorted(lift.iterdir()) if p.suffix in ('.h', '.cpp')}}, sort_keys=True))
    else:
        validate_sites(lift, hooks)
    # Header changes can affect every caller. Otherwise identical source files
    # reuse stock objects, and only changed shards/module glue are recompiled.
    headers_changed = any(not (stock_lift / p.name).is_file() or p.read_bytes() != (stock_lift / p.name).read_bytes()
                          for p in lift.glob('*.h'))
    sources = {p.stem: p for p in lift.glob('*.cpp') if headers_changed or not (stock_lift / p.name).is_file()
               or p.read_bytes() != (stock_lift / p.name).read_bytes()}
    print(f'Native hooks: {len(sources)} generated objects need compiling; stock sources unchanged', flush=True)
    return lift, sources


def validate_sites(lift, hooks):
    counts = {}
    for path in lift.glob('*.cpp'):
        body = path.read_text(encoding='utf-8')
        for name, address in re.findall(r'(nx_site_inline|nx_hook_entry)\(c,\s*0x([0-9a-f]+)ULL\)', body):
            key = (name, int(address, 16))
            counts[key] = counts.get(key, 0) + 1
        if 'MonadoDps' in body or 'xenoArtClips' in body:
            raise ValueError('Generated code contains legacy callback substitutions.')
    for kind, address, _ in hooks:
        call = 'nx_hook_entry' if kind == 'entryhook' else 'nx_site_inline'
        if counts.get((call, address)) != 1:
            raise ValueError(f'Native hook {kind} {address:x} must be generated exactly once.')
