# SPDX-License-Identifier: GPL-3.0-or-later
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from pathlib import PureWindowsPath
import argparse
import hashlib
import os
import re
import subprocess
import sys

root = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description="Relink the DPS meter from a compatible Monado Next installation.")
parser.add_argument("--package", type=Path, required=True)
parser.add_argument("--install", type=Path, required=True)
parser.add_argument("--baseline", type=Path)
parser.add_argument("--original", type=Path)
parser.add_argument("--original-sha256", required=True)
parser.add_argument("--output", type=Path, default=root / "stage/xcde.dps-next.exe")
args = parser.parse_args()
package = args.package.resolve(strict=True)
install = args.install.resolve(strict=True)
baseline = (args.baseline or package / ".local/xcde-baseline").resolve(strict=True)
lift = install / "build/lift/main"
objects = install / "build/obj-zig/objects.rsp"
zig = baseline / "tools/build/zig/zig.exe"
include = baseline / "third_party/nxrecomp/recomp/include"
stub = baseline / "xc2/src/xc2_stub.cpp"
sys.path.insert(0, str(baseline / "tools/python/Lib/site-packages"))
sys.path.insert(0, str(root / 'src'))
from xeno_dps_signatures import ART_LAYOUT_EDITS, ART_PALETTE_EDIT, ART_PALETTE_ENTRY, CONTEXT_INPUT_EDITS, COOLDOWN_UPDATE, ENEMY_NAME_EDITS, TRIAL_SHOP_EDITS, verify_main

if not __debug__:
    raise SystemExit("Compatibility checks require Python to run without optimization.")
verify_main(install / "exefs/main")
with (args.original or (install / "xcde.exe")).open("rb") as original:
    digest = hashlib.file_digest(original, "sha256").hexdigest()
assert digest == args.original_sha256.lower(), "The verified original executable changed before relinking."

output = args.output.resolve()
destination = output.parent
objroot = root / "obj"
objroot.mkdir(exist_ok=True)
destination.mkdir(exist_ok=True)
edits = {
    **ENEMY_NAME_EDITS,
    **TRIAL_SHOP_EDITS,
    **ART_LAYOUT_EDITS,
    **CONTEXT_INPUT_EDITS,
    ART_PALETTE_ENTRY: ART_PALETTE_EDIT,
    COOLDOWN_UPDATE: COOLDOWN_UPDATE + '\n  MonadoDpsCompanionCooldowns(c);',
    'nx_site_inline(c, 0x71004fe470ULL);': 'nx_site_inline(c, 0x71004fe470ULL); MonadoDpsDamage(c, true);',
    'nx_site_inline(c, 0x71004fc8a4ULL);': 'nx_site_inline(c, 0x71004fc8a4ULL); MonadoDpsDamage(c, false);',
    'void f_7100400350(Ctx *__restrict c) {': 'void f_7100400350(Ctx *__restrict c) {\n  MonadoDpsEncounter(c, true);',
    'void f_7100400090(Ctx *__restrict c) {': 'void f_7100400090(Ctx *__restrict c) {\n  MonadoDpsEncounter(c, false);',
    'void f_71000316a0(Ctx *__restrict c) {': 'void f_71000316a0(Ctx *__restrict c) {\n  MonadoDpsBattleResult();',
}
world_accessor = (
    'void f_710061c960(Ctx *__restrict c) {\n'
    '  c->fn = 0x710061c960ULL;\n'
    '  {  uint64_t a = c->x[0] + 0ULL; c->x[8] = (uint64_t)(rd64(a));  }\n'
    '  {  uint64_t a = c->x[8] + 0ULL; c->x[8] = (uint64_t)(rd64(a));  }\n'
    '  {  uint64_t a = c->x[8] + 1656ULL; c->x[8] = (uint64_t)(rd64(a));  }\n'
)
edits[world_accessor] = world_accessor + '  MonadoDpsObserveWorld(c->x[8]);\n'
for return_address, import_address in (
    (0x97aa34, 0x9d2750), (0x97aaa0, 0x9d2760), (0x97aacc, 0x9d2770),
    (0x97ab08, 0x9d2780), (0x97ab88, 0x9d2790),
):
    call = f'c->x[30] = 0x{0x7100000000 + return_address:x}ULL; f_{0x7100000000 + import_address:x}(c);'
    edits[call] = call + '\n  MonadoDpsController(c);'
found = {needle: 0 for needle in edits}
sites_file = package / "config/sites-main.txt"
required_sites = set(re.findall(r"^inline ([0-9a-f]+)$", sites_file.read_text(encoding="utf-8"), re.M))
assert required_sites and hashlib.sha256(sites_file.read_bytes()).hexdigest() == (
    "d07a1af405c3ced49c141166094350675053607ab0fdd5201c15e75358f29f10"
)
observed_sites = set()
replacements = {}
for shard in sorted(lift.glob('c_*.cpp')):
    body = shard.read_text(encoding='utf-8')
    observed_sites.update(re.findall(r"nx_site_inline\(c, 0x([0-9a-f]+)ULL\)", body))
    for needle, replacement in edits.items():
        count = body.count(needle)
        if count:
            found[needle] += count
            body = body.replace(needle, replacement)
    if not any(replacement in body for replacement in edits.values()):
        continue
    source = objroot / shard.name
    source.write_text(
        '#include <nxrecomp/ctx.h>\nvoid MonadoDpsDamage(Ctx*, bool);\nvoid MonadoDpsEncounter(Ctx*, bool);\n'
        'void MonadoDpsBattleResult();\nvoid MonadoDpsObserveWorld(uint64_t);\n'
        'void MonadoDpsController(Ctx*);\nvoid MonadoDpsCompanionCooldowns(Ctx*);\n'
        'void MonadoDpsReadingEnemyName(bool);\nvoid MonadoDpsEnemyName(Ctx*);\n'
        'void MonadoDpsTrialShop(bool);\nint MonadoDpsArtShortcut(Ctx*);\n'
        'void MonadoDpsArtLayout(Ctx*, uint64_t (&)[9][4], void (*)(Ctx*));\nvoid MonadoDpsArtRefresh(Ctx*, void (*)(Ctx*));\nvoid MonadoDpsArtBackdrop(Ctx*);\n'
        'void MonadoDpsQte(Ctx*, bool);\nvoid MonadoDpsQteView(Ctx*);\nvoid MonadoDpsActionPrompt(Ctx*, bool);\nvoid MonadoDpsQuestPrompt(Ctx*, bool);\nvoid MonadoDpsDirectModifier(Ctx*);\n' + body,
        encoding='utf-8',
    )
    replacements[shard.stem] = source.with_suffix('.o')
assert all(count == 1 for count in found.values()), found
assert required_sites <= observed_sites, sorted(required_sites - observed_sites)

compiled_stub = objroot / 'xc2_stub.cpp'
text = stub.read_text(encoding='utf-8')
entry = 'int main(int argc, char **argv) {'
assert text.count(entry) == 1
compiled_stub.write_text(text.replace(entry, 'void MonadoDpsStart();\n\n' + entry + '\n    MonadoDpsStart();'), encoding='utf-8')

env = os.environ.copy()
env.update(ZIG_GLOBAL_CACHE_DIR=str(root / 'zig-global'), ZIG_LOCAL_CACHE_DIR=str(root / 'zig-local'))
base = [str(zig), 'c++', '-target', 'x86_64-windows-gnu']
compile_flags = base + [
    '-std=c++20', '-O1', '-w', '-fno-exceptions', '-fno-rtti', '-fno-strict-aliasing',
    '-ffp-contract=off', '-fno-math-errno', '-fno-threadsafe-statics', '-DNX_INLINE_INDIRECT',
    '-I' + str(include), '-I' + str(lift),
]

def run(args):
    print('>', *map(str, args), flush=True)
    subprocess.run(list(map(str, args)), cwd=root, env=env, check=True)

def compile_shard(obj):
    run(compile_flags + ['-c', obj.with_suffix('.cpp'), '-o', obj])

with ThreadPoolExecutor(max_workers=3) as executor:
    list(executor.map(compile_shard, replacements.values()))

link_objects = []
swapped = set()
object_root = objects.parent.resolve()
for line in objects.read_text(encoding='utf-8-sig').splitlines():
    # A completed Monado Next setup writes absolute paths here. If the player
    # moves it, reuse the same object path under the selected installation.
    parts = PureWindowsPath(line.strip('"')).parts
    locations = [i for i in range(len(parts) - 2)
                 if tuple(part.lower() for part in parts[i:i + 2]) == ('build', 'obj-zig')]
    if not locations or '..' in parts[locations[-1] + 2:]:
        raise ValueError('Unrecognized local object path in objects.rsp.')
    obj = object_root.joinpath(*parts[locations[-1] + 2:]).resolve(strict=True)
    if not obj.is_file() or not obj.is_relative_to(object_root):
        raise ValueError(f'Object is outside the selected installation: {obj}')
    if obj.parent.name == 'main' and obj.stem in replacements:
        swapped.add(obj.stem)
        obj = replacements[obj.stem]
    link_objects.append(f'"{obj}"')
assert swapped == replacements.keys()
rsp = objroot / 'dps-objects.rsp'
rsp.write_text('\n'.join(link_objects) + '\n', encoding='utf-8')
resource = objects.parent / 'app.rc'
resources = [resource] if resource.is_file() else []

run(base + [
    '-std=c++20', '-O1', '-fno-exceptions', '-fno-rtti', '-Wl,--strip-debug',
    '-DXC2_MODULES_7', '@' + str(rsp), compiled_stub,
    root / 'src/xeno_dps.cpp', '-I' + str(include), '-I' + str(stub.parent),
    baseline / 'runtime/xc2_rt.lib', '-luser32', '-lgdi32', *resources, '-o', output,
])
sys.path.insert(0, str(baseline / 'engine'))
from xc2_setup import clear_high_entropy_va
clear_high_entropy_va(output)
print(f'DPS executable: {output} ({output.stat().st_size:,} bytes)', flush=True)
