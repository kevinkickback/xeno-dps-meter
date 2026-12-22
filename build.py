# SPDX-License-Identifier: GPL-3.0-or-later
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import argparse
import hashlib
import os
import re
import subprocess
import sys

root = Path(__file__).resolve().parent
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
from nxrecomp.nso import nso_info

if not __debug__:
    raise SystemExit("Compatibility checks require Python to run without optimization.")
build_id = "bb7b2f62784f5faa1282aa5f5c61ef168763dcd7000000000000000000000000"
image_path = install / "exefs/main"
info = nso_info(image_path.read_bytes())
assert info["build_id"] == build_id and all(segment["sha_ok"] for segment in info["segments"])
with (args.original or (install / "xcde.exe")).open("rb") as original:
    digest = hashlib.file_digest(original, "sha256").hexdigest()
assert digest == args.original_sha256.lower(), "The verified original executable changed before relinking."
image = info["segments"][0]["data"]
assert info["segments"][0]["vaddr"] == 0
for address, signature in {
    0x4fe468: 'a83240b908791112e00f803d0801092ae84300b9',
    0x4fc89c: '280104b8e88340b92001833c09028c120801090a',
    0x4fc7a0: 'e83700b9',
    0x4fc8a8: '09028c120801090ae93740b92801082a29018052',
    # The native HUD takes damage bit 8 and uses it for the critical animation.
    0x4fde34: '292c40b9490080364a0700344b3400f06b611191200840fdea1b00b92a210853ea7300392a3d0f53',
    0x22df60: 'c84a00f0086111917fe200b9fd7b41a908410091686a00f9',
    0x22e06c: '2080c03c286041f803c00339f30300aaf40302aa08600ef82800805200808d3c',
    0x22ec30: '09b343393f05007141010054293e0090294d0591aa3d00b04a4939911f010072a80180524101899a',
    0x400090: '7f2303d5e80f1cfcfdfb00a9',
    0x400350: '7f2303d5e80f1cfcfdfb00a9',
    0x0316a0: '7f2303d5ff4303d1fd7b07a9',
    0x0316e4: '214e009021bc3d91',
    0x4e45e4: '1f050071a80180520201959aa8be0094',
    0x4e4614: '880a4079685a0179',
    0x61cb70: '080040f9a92d00f0080140f9',
    0x61c960: '080040f9080140f9083d43f900010391c0035fd6',
    0x58cf30: 'a83200b0e023009108f543f9080140f9',
    0x58cf68: '0848453900050153',
    0x0e4530: '084c483900050153',
    0x58d610: '004952d3',
    0x58d650: '005d57d3',
    0x2496cc: '08a840f9680318b7',
    0x3290c: 'e8003037480118b7',
    0x58e5a8: '010780520110a072644bed97',
    0x51cdc8: '284d289b0241029144ddff97',
    0x61ca90: '295142f9290180b9089948f9007969f8',
    0x5c2158: 'e803152ad716088be8865ff8092100d1',
    0x5c4df0: 'c02100d000501191',
    0x5b9220: '602100b0006c1a91',
    0x5b3cc0: 'c02100d000003d91',
    0x5b8710: '202200b000883591',
    # GetNpadState and the game's next instruction for each supported pad style.
    0x97aa28: 'e0030091a11300d1485f0194e2030091e00313aa',
    0x97aa94: 'a11300d1b8c20eb9315f0194e2030091e00313aa',
    0x97aac0: 'e0030091a11300d12a5f0194e2030091e00313aa',
    0x97aafc: 'e0030091a11300d11f5f0194e2030091e00313aa',
    0x97ab7c: 'e0030091a11300d1035f0194e2030091e00313aa',
}.items():
    expected = bytes.fromhex(signature)
    actual = image[address:address + len(expected)]
    assert actual == expected, (hex(address), actual.hex())

output = args.output.resolve()
destination = output.parent
objroot = root / "obj"
objroot.mkdir(exist_ok=True)
destination.mkdir(exist_ok=True)
edits = {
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
        'void MonadoDpsBattleResult();\nvoid MonadoDpsObserveWorld(uint64_t);\nvoid MonadoDpsController(Ctx*);\n' + body,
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
for line in objects.read_text(encoding='ascii').splitlines():
    obj = Path(line.strip('"'))
    assert obj.is_file() and obj.is_relative_to(install)
    if obj.parent.name == 'main' and obj.stem in replacements:
        swapped.add(obj.stem)
        obj = replacements[obj.stem]
    link_objects.append(f'"{obj}"')
assert swapped == replacements.keys()
rsp = objroot / 'dps-objects.rsp'
rsp.write_text('\n'.join(link_objects) + '\n', encoding='ascii')
resource = objects.parent / 'app.rc'
resources = [resource] if resource.is_file() else []

run(base + [
    '-std=c++20', '-O1', '-fno-exceptions', '-fno-rtti', '-Wl,--strip-debug',
    '-DXC2_MODULES_7', '@' + str(rsp), compiled_stub,
    root / 'monado_dps.cpp', '-I' + str(include), '-I' + str(stub.parent),
    baseline / 'runtime/xc2_rt.lib', '-luser32', '-lgdi32', *resources, '-o', output,
])
sys.path.insert(0, str(baseline / 'engine'))
from xc2_setup import clear_high_entropy_va
clear_high_entropy_va(output)
print(f'DPS executable: {output} ({output.stat().st_size:,} bytes)', flush=True)
