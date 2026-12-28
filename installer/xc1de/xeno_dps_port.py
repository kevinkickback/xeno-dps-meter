# SPDX-License-Identifier: GPL-3.0-or-later
"""Relink the meter into XC1DE NS2 Recomp 0.0.4 using its own build pipeline."""

from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import subprocess

from xeno_dps_signatures import ART_LAYOUT_EDITS, ART_PALETTE_EDIT, ART_PALETTE_ENTRY, CONTEXT_INPUT_EDITS, COOLDOWN_UPDATE, ENEMY_NAME_EDITS, GUEST_SIGNATURES, TRIAL_SHOP_EDITS, verify_main


SOURCE = Path(__file__).with_name("xeno_dps_meter.cpp")
SIGNATURES = Path(__file__).with_name("xeno_dps_signatures.py")
DIRECT = "  c->x[30] = 0x71004fe480ULL; f_71004ff560(c);"
LINKED = "  c->x[30] = 0x71004fc8c8ULL; f_71004ff560(c);"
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
WORLD = """void f_710061c960(Ctx *__restrict c) {
  c->fn = 0x710061c960ULL;
  {  uint64_t a = c->x[0] + 0ULL; c->x[8] = (uint64_t)(rd64(a));  }
  {  uint64_t a = c->x[8] + 0ULL; c->x[8] = (uint64_t)(rd64(a));  }
  {  uint64_t a = c->x[8] + 1656ULL; c->x[8] = (uint64_t)(rd64(a));  }"""
DECLARATIONS = """#include <nxrecomp/ctx.h>
void MonadoDpsDamage(Ctx*, bool);
void MonadoDpsEncounter(Ctx*, bool);
void MonadoDpsBattleResult();
void MonadoDpsObserveWorld(uint64_t);
void MonadoDpsController(Ctx*);
void MonadoDpsCompanionCooldowns(Ctx*);
void MonadoDpsReadingEnemyName(bool);
void MonadoDpsEnemyName(Ctx*);
void MonadoDpsTrialShop(bool);
int MonadoDpsArtShortcut(Ctx*);
void MonadoDpsArtLayout(Ctx*, uint64_t (&)[9][4], void (*)(Ctx*));
void MonadoDpsArtRefresh(Ctx*, void (*)(Ctx*));
void MonadoDpsArtBackdrop(Ctx*);
void MonadoDpsQte(Ctx*, bool);
void MonadoDpsQteView(Ctx*);
void MonadoDpsActionPrompt(Ctx*, bool);
void MonadoDpsQuestPrompt(Ctx*, bool);
void MonadoDpsDirectModifier(Ctx*);
"""


def digest(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def fingerprint():
    return [digest(path) for path in (Path(__file__), SOURCE, SIGNATURES, SOURCE.parent / "third_party/bcdec/bcdec.h")]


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


def edits():
    result = {
        **ENEMY_NAME_EDITS,
        **TRIAL_SHOP_EDITS,
        **ART_LAYOUT_EDITS,
        **CONTEXT_INPUT_EDITS,
        ART_PALETTE_ENTRY: ART_PALETTE_EDIT,
        COOLDOWN_UPDATE: COOLDOWN_UPDATE + "\n  MonadoDpsCompanionCooldowns(c);",
        DIRECT: "  MonadoDpsDamage(c, true);\n" + DIRECT,
        LINKED: "  MonadoDpsDamage(c, false);\n" + LINKED,
        WORLD: WORLD + "\n  MonadoDpsObserveWorld(c->x[8]);",
    }
    for address, call in {
        0x400350: "MonadoDpsEncounter(c, true);",
        0x400090: "MonadoDpsEncounter(c, false);",
        0x0316a0: "MonadoDpsBattleResult();",
    }.items():
        entry = f"void f_{0x7100000000 + address:x}(Ctx *__restrict c) {{"
        result[entry] = entry + "\n  " + call
    for address, import_address in zip(
        (0x97aa34, 0x97aaa0, 0x97aacc, 0x97ab08, 0x97ab88),
        range(0x9d2750, 0x9d27a0, 0x10),
    ):
        call = f"c->x[30] = 0x{0x7100000000 + address:x}ULL; f_{0x7100000000 + import_address:x}(c);"
        result[call] = call + "\n  MonadoDpsController(c);"
    return result


def instrument(lift, work):
    replacements = edits()
    counts = dict.fromkeys(replacements, 0)
    edited = {}
    for shard in sorted(lift.glob("c_*.cpp")):
        body = shard.read_text(encoding="utf-8")
        original = body
        for needle, replacement in replacements.items():
            count = original.count(needle)
            if count:
                counts[needle] += count
                body = body.replace(needle, replacement)
        if body != original:
            path = work / shard.name
            path.write_text(DECLARATIONS + body, encoding="utf-8")
            edited[shard.stem] = path
    mismatches = [needle.splitlines()[0] for needle, count in counts.items() if count != 1]
    if mismatches:
        raise ValueError("XC1DE lifted hook mismatch: " + "; ".join(mismatches))
    return edited


def prepare(install, zig, flags, include, stub, rsp, jobs):
    check_main(install)
    work = install / "build/xeno-dps"
    work.mkdir(exist_ok=True)
    lift = install / "build/lift/main"
    sources = instrument(lift, work)
    base = [str(zig), "c++", *flags, "-I" + str(include), "-I" + str(lift)]

    def compile_shard(source):
        obj = source.with_suffix(".o")
        subprocess.run(base + ["-c", str(source), "-o", str(obj)], check=True, cwd=install)
        return obj

    with ThreadPoolExecutor(max_workers=min(jobs or 3, len(sources))) as pool:
        replacements = dict(zip(sources, pool.map(compile_shard, sources.values())))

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
    return port_rsp, port_stub


def marker(exe):
    return exe.parent / "build/xeno-dps/boot.sha256"


def matches(exe):
    stamp = marker(exe)
    return stamp.is_file() and stamp.read_text(encoding="ascii").strip() == digest(exe)


def install_boot(candidate, exe):
    checksum = digest(candidate)
    stamp = marker(exe)
    pending = stamp.with_suffix(".tmp")
    pending.write_text(checksum + "\n", encoding="ascii")
    os.replace(candidate, exe)
    os.replace(pending, stamp)
