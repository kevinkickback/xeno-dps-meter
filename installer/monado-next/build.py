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
parser = argparse.ArgumentParser(description="Build the DLL loader from a compatible Monado Next installation.")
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
support = root / ('src' if (root / 'src/xeno_dll.py').is_file() else 'installer/runtime')
sys.path.insert(0, str(support))
from xeno_dps_signatures import verify_main
from xeno_hook_build import prepare_sites, bridge_import_library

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
stock_lift = lift
lift, sources = prepare_sites(install / 'exefs/main', stock_lift, package / 'config/sites-main.txt',
                              objroot, 'Monado', 'xc2ns2')
replacements = {name: path.with_suffix('.o') for name, path in sources.items()}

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
    support / 'xeno_loader.cpp', '-I' + str(include), '-I' + str(stub.parent),
    bridge_import_library(install / 'xc2_rt.dll', zig, objroot), '-luser32', '-lgdi32', *resources, '-o', output,
])
sys.path.insert(0, str(baseline / 'engine'))
from xc2_setup import clear_high_entropy_va
clear_high_entropy_va(output)
print(f'DPS executable: {output} ({output.stat().st_size:,} bytes)', flush=True)
