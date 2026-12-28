# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the DLL loader using XC1DE NS2 Recomp 0.0.4's own build pipeline."""

from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
import json
import os
from pathlib import Path
import subprocess

from xeno_dps_signatures import GUEST_SIGNATURES, verify_main
from xeno_hook_build import prepare_sites, bridge_import_library
from xeno_dll_build import loader_fingerprint


SOURCE = Path(__file__).with_name("xeno_dps_meter.cpp")
LOADER = SOURCE.with_name("xeno_loader.cpp")
SIGNATURES = Path(__file__).with_name("xeno_dps_signatures.py")
# Morpheus Cheat Manager collection's direct and linked code cave pairs.
# Check both caves as a pair so an arbitrary rewrite at the original store is rejected.
DAMAGE_CAVES = (
    ((80, "c7c4b45ee7e6b0c833e409f91d75e81d20f5574c1821be3ac2f61533a957c740"),
     (76, "0907d021e8e77c1683e46f56ac50cdff0ff3b3976853bdf36e928d084f376d2b")),
    ((80, "b5c31f1c3e01b55f9783c9d574d018f65dd615da4089c8c2a7cedb321e95d30e"),
     (76, "04b464873bf47dfbf1983dcb6aaae4219248992db278f70a99802c3cee3c2059")),
    ((80, "32499f0fd7466b21d9e557493bff712732454fce38849312b47a47ffc7b83058"),
     (76, "d7d594b3151d4cfba2b1fb0341f55aa31d5dafc013227cd725f58e477a1f078d")),
    ((60, "7c9f0812f291bf9a9aa5d2a42a0289caf6c88ad21f45da26a544f72eb1f2548d"),
     (56, "b21f858b1b892b145f22376fc47b23b35b4c4f4ab9754547a5529263a2f56931")),
)


def digest(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def fingerprint():
    include = SOURCE.parent.parent / 'third_party/nxrecomp/recomp/include'
    # Only the compiled host/interface contract requires an executable relink.
    # Installer, validation and payload edits do not change that interface.
    return [loader_fingerprint('Recomp', include)]


def verify_runtime(install, packaged_runtime):
    runtime = install / "xc1de_rt.dll"
    if not runtime.is_file() or digest(runtime) != digest(packaged_runtime):
        raise ValueError("The installed XC1DE runtime must match its package before adding Xeno DPS.")


def damage_overrides(image):
    branches = ((0x4fe470, "8c521394"), (0x4fc8a4, "9b591394"))
    if not all(image[address:address + 4] == bytes.fromhex(branch) for address, branch in branches):
        return {}
    for pair in DAMAGE_CAVES:
        if all(hashlib.sha256(image[address:address + size]).hexdigest() == expected
               for address, (size, expected) in zip((0x9d2ea0, 0x9d2f10), pair)):
            prefixes = {}
            for (address, branch), guard in zip(branches, (0x4fe468, 0x4fc89c)):
                original = GUEST_SIGNATURES[guard]
                byte_index = 2 * (address - guard)
                prefixes[guard] = original[:byte_index] + branch + original[byte_index + 8:]
            return prefixes
    raise ValueError("Unrecognized XC1DE party damage cheat code caves.")


def check_main(install):
    verify_main(install / "exefs/main")
    patched = install / "build/exefs-patched"
    state = patched / "m3_state.json"
    if state.is_file() and json.loads(state.read_text(encoding="utf-8")).get("active"):
        verify_main(patched / "main", damage_overrides)


def prepare(install, zig, flags, include, stub, rsp, jobs):
    check_main(install)
    work = install / "build/xeno-dps"
    work.mkdir(exist_ok=True)
    cache = Path(os.environ.get('XENO_RECOMP_BUILD_CACHE', str(work)))
    cache.mkdir(parents=True, exist_ok=True)
    lift = install / "build/lift/main"
    main = install / 'exefs/main'
    patched = install / 'build/exefs-patched'
    if (patched / 'm3_state.json').is_file() and json.loads((patched / 'm3_state.json').read_text()).get('active'):
        main = patched / 'main'
    lift, sources = prepare_sites(main, lift, install / 'app/xc1de/sites/sites-main.txt',
                                 cache, 'Recomp', 'xc1dens2')
    base = [str(zig), "c++", *flags, "-I" + str(include), "-I" + str(lift)]
    # Reuse only objects whose source, compiler, flags, headers and output
    # hashes still match. The installer cache survives game-folder cleanup.
    inputs = {'compiler': digest(Path(zig)), 'command': base,
              'headers': {str(p): digest(p) for p in sorted(include.rglob('*.h'))},
              'lift_headers': {p.name: digest(p) for p in sorted(lift.glob('*.h'))}}
    contract = hashlib.sha256(json.dumps(inputs, sort_keys=True).encode()).hexdigest()
    record = lift.parent / 'compiled.json'
    try:
        previous = json.loads(record.read_text()) if record.is_file() else {}
    except (OSError, ValueError):
        previous = {}
    if not isinstance(previous, dict): previous = {}
    saved = previous.get('objects', {}) if previous.get('contract') == contract else {}
    if not isinstance(saved, dict): saved = {}
    replacements = {}
    todo = {}
    for name, source in sources.items():
        obj = source.with_suffix('.o')
        entry = saved.get(name, {})
        if not isinstance(entry, dict): entry = {}
        if entry.get('source') == digest(source) and obj.is_file() and entry.get('object') == digest(obj):
            replacements[name] = obj
        else:
            todo[name] = source
    print(f'Native hooks: reusing {len(replacements)} verified objects; compiling {len(todo)}', flush=True)

    def compile_shard(source):
        obj = source.with_suffix(".o")
        subprocess.run(base + ["-c", str(source), "-o", str(obj)], check=True, cwd=install)
        return obj

    with ThreadPoolExecutor(max_workers=max(1, min(jobs or 3, len(todo)))) as pool:
        pending = {pool.submit(compile_shard, source): name for name, source in todo.items()}
        print(f'@xeno-compile {len(replacements)} {len(sources)}', flush=True)
        for future in as_completed(pending):
            replacements[pending[future]] = future.result()
            print(f'@xeno-compile {len(replacements)} {len(sources)}', flush=True)
    output = {'contract': contract, 'objects': {name: {'source': digest(sources[name]), 'object': digest(obj)}
                                              for name, obj in replacements.items()}}
    temporary = record.with_suffix('.json.tmp')
    temporary.write_text(json.dumps(output, sort_keys=True))
    os.replace(temporary, record)

    objects = rsp.parent.resolve()
    merged = []
    swapped = set()
    for line in rsp.read_text(encoding="utf-8").splitlines():
        obj = Path(line.strip('"')).resolve(strict=True)
        relative = obj.relative_to(objects)
        if relative.parts[0] == "main" and obj.stem in replacements:
            if obj.stem in swapped:
                raise ValueError(f"Multiple stock XC1DE objects for {obj.stem}")
            swapped.add(obj.stem)
            obj = replacements[obj.stem]
        merged.append(f'"{obj}"\n')
    if swapped != replacements.keys():
        raise ValueError("The XC1DE response file is missing a meter hook shard.")
    port_rsp = work / "objects.rsp"
    port_rsp.write_text("".join(merged), encoding="utf-8")

    original = stub.read_text(encoding="utf-8")
    entry = "int main(int argc, char **argv) {"
    check = "    if (const int rc = check_build_pair()) return rc;"
    if original.count(entry) != 1 or original.count(check) != 1:
        raise ValueError("Unexpected XC1DE boot stub.")
    port_stub = work / stub.name
    port_stub.write_text(original.replace(entry, "void MonadoDpsStart();\n\n" + entry).replace(
        check, check + "\n    MonadoDpsStart();"), encoding="utf-8")
    print('@xeno-detail Linking game executable', flush=True)
    return port_rsp, port_stub


def marker(exe):
    return exe.parent / "build/xeno-dps/boot.sha256"


def matches(exe):
    stamp = marker(exe)
    record = exe.parent / 'build/xeno-dps/loader.json'
    if not stamp.is_file() or not record.is_file(): return False
    saved = json.loads(record.read_text())
    contract = saved.get('fingerprint')
    # Older records also hashed three Python build helpers. Accept their
    # unchanged loader contract only with the recorded executable hash intact.
    return isinstance(contract, list) and len(contract) in (1, 4) and contract[0] == fingerprint()[0] and \
        stamp.read_text(encoding="ascii").strip() == saved.get('exe') == digest(exe)


def install_boot(candidate, exe):
    checksum = digest(candidate)
    stamp = marker(exe)
    pending = stamp.with_suffix(".tmp")
    pending.write_text(checksum + "\n", encoding="ascii")
    os.replace(candidate, exe)
    os.replace(pending, stamp)
    (stamp.parent / "loader.json").write_text(json.dumps({"exe": checksum, "fingerprint": fingerprint()}))


def runtime_imports(install, zig):
    return bridge_import_library(install / "xc1de_rt.dll", zig, install / "build/xeno-dps")
