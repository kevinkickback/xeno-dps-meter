# SPDX-License-Identifier: GPL-3.0-or-later
"""Install the combat tools DLL and loader into an existing XC1DE 0.0.4 setup."""

import argparse
import configparser
import ctypes
import hashlib
import json
from datetime import datetime
import os
from pathlib import Path
import shutil
import subprocess
import struct
import sys
import zlib


ROOT = Path(__file__).resolve().parents[2]
SUPPORT = ROOT / ("src" if (ROOT / "src/xeno_dll.py").is_file() else "installer/runtime")
sys.path.insert(0, str(ROOT / "installer"))
import xeno_files
PORT_FILES = ("xeno_dps_port.py", "xeno_dps_signatures.py", "xeno_dps_meter.cpp",
              "xeno_dps_prompt_hud.wilay", "xeno_dps_prompt_ps.rgba",
              "xeno_hook_build.py", "xeno_hook_sites.def", "xeno_hook_words.json", "xeno_hooks.h",
              "third_party/nxrt/hooks.h", "third_party/nxrt/hooks.cpp", "third_party/nxrt/abi.h",
              "third_party/nxrt/log.h", "third_party/nxrt/NOTICE.md", "third_party/monado/key_prompts.h",
              "third_party/monado/NOTICE.md", "third_party/monado/prompts.py",
              "xeno_dll_build.py", "xeno_dll.py", "xeno_loader.cpp", "xeno_payload.cpp", "xeno_mod_api.h", "xeno_hook_contract.h")
LOADER_FILES = ("xeno_dps_signatures.py", "xeno_hook_build.py", "xeno_hook_sites.def", "xeno_hook_words.json",
                "xeno_dll.py", "xeno_loader.cpp", "xeno_mod_api.h", "xeno_hook_contract.h")
DEPLOY_FILES = ("xeno_dps_port.py", "xeno_dps_prompt_hud.wilay", "xeno_dps_prompt_ps.rgba", *LOADER_FILES)
BCDEC = Path("third_party/bcdec/bcdec.h")
PROMPT_RUNTIME_HASH = "0602eff77496d3dff20cc02dcf5063bc096dc109c8f4343744d0e6afabee6164"
STOCK_SETUP_SHA256 = "b89c21f6236a9266a41d02de0df680e912034cd7263f5b2fa0b5be8aaf58825c"


def prepare_prompt_art(install, engine):
    ini = configparser.ConfigParser(interpolation=None, strict=False)
    ini.read(install / "nxrt.ini", encoding="utf-8-sig")
    dlc = install / ini.get("aoc", "dir", fallback="game/dlc") / "0100ff500e34b001/romfs"
    romfs = install / ini.get("fs", "romfs", fallback="romfs")
    relative = Path("menu/image/icon_button_hud.wilay")
    for source in (dlc / relative, romfs / relative):
        if not source.is_file() or source.stat().st_size > 4 * 1024 * 1024:
            continue
        atlas = source.read_bytes()
        if atlas.startswith(b"xbc1") and len(atlas) >= 48:
            version, size, packed = struct.unpack_from("<III", atlas, 4)
            if version != 1 or size > 4 * 1024 * 1024 or packed > len(atlas) - 48:
                continue
            payload = zlib.decompressobj()
            atlas = payload.decompress(atlas[48:48 + packed], size + 1)
            if len(atlas) != size or not payload.eof:
                continue
        if atlas.startswith(b"LAHD") and atlas.endswith(b"LBIM"):
            replace_bytes(engine / "xeno_dps_prompt_hud.wilay", atlas)
            break
    else:
        (engine / "xeno_dps_prompt_hud.wilay").unlink(missing_ok=True)

    # The packaged XC1DE runtime paints PlayStation prompts into live textures,
    # so no PlayStation image exists on disk. Use its own glyph renderer offline
    # for the known DLL only. Output stays in the player's installation.
    runtime = install / "xc1de_rt.dll"
    output = engine / "xeno_dps_prompt_ps.rgba"
    if hashlib.sha256(runtime.read_bytes()).hexdigest() != PROMPT_RUNTIME_HASH:
        output.unlink(missing_ok=True)
        return

    class NativeVector(ctypes.Structure):
        _fields_ = [(name, ctypes.c_void_p) for name in ("begin", "end", "capacity")]

    class NativeArt(ctypes.Structure):
        _fields_ = [("flags", ctypes.c_uint32), ("shape", ctypes.c_uint32), ("label", ctypes.c_char_p)]

    size = 96
    with os.add_dll_directory(str(install)):
        dll = ctypes.WinDLL(str(runtime))
        render = ctypes.WINFUNCTYPE(ctypes.c_void_p, ctypes.POINTER(NativeVector), ctypes.c_uint32,
                                    ctypes.POINTER(NativeArt), ctypes.c_int32, ctypes.c_float)(dll._handle + 0x276d0)
        release = ctypes.WINFUNCTYPE(None, ctypes.c_void_p, ctypes.c_size_t)(dll._handle + 0x97dcf0)
        images = []
        for shape in range(4):
            result = NativeVector()
            render(ctypes.byref(result), size, ctypes.byref(NativeArt(0, shape, None)), 2, 0.0)
            try:
                if not result.begin or not result.end or result.end - result.begin != size * size * 4:
                    raise ValueError("Unexpected XC1DE PlayStation glyph raster size.")
                images.append(ctypes.string_at(result.begin, result.end - result.begin))
            finally:
                if result.begin:
                    capacity = result.capacity - result.begin
                    # The MSVC vector's large allocations retain the raw pointer before its aligned data.
                    raw = ctypes.c_void_p.from_address(result.begin - 8).value if capacity >= 4096 else result.begin
                    release(raw, capacity + 39 if capacity >= 4096 else capacity)
        replace_bytes(output, b"".join(images))
IMPORT = "sys.path.insert(0, str(Path(__file__).resolve().parent))\nimport xeno_dps_port\n"
COPY_DLL = """    for dll in cur_paths:
        if not r.dry:
            shutil.copy2(str(dll), str(Path(install) / dll.name))"""
STOCK_LINK = """    if r.run(argv) != 0:
        return r.end_step("link", started, False, "the exe did not link")
    if not r.dry and exe.is_file() and clear_high_entropy_va(exe):
        r.log("  patched %s: cleared HIGH_ENTROPY_VA" % exe.name)"""
PORT_LINK = """    candidate = install / "build/xeno-dps/xc1de_boot.candidate.exe"
    if not r.dry:
        try:
            r.log("  xeno-dps: checking guest signatures and compiling battle and input hooks")
            port_rsp, port_stub = xeno_dps_port.prepare(install, zig, compile_flags, inc, stub, rsp, jobs)
            argv[argv.index(str(rtlib))] = str(xeno_dps_port.runtime_imports(install, zig))
            argv[argv.index("@" + str(rsp))] = "@" + str(port_rsp)
            argv[argv.index(str(stub))] = str(port_stub)
            argv[-1] = str(candidate)
            argv.extend(["-std=c++20", "-DXENO_DPS_XC1DE", str(xeno_dps_port.LOADER), "-luser32", "-lgdi32"])
            candidate.unlink(missing_ok=True)
        except (OSError, ValueError, subprocess.CalledProcessError) as error:
            return r.end_step("link", started, False, f"Xeno DPS: {error}")
    if r.run(argv) != 0:
        return r.end_step("link", started, False, "the Xeno DPS boot executable did not link")
    if not r.dry:
        try:
            clear_high_entropy_va(candidate)
            xeno_dps_port.install_boot(candidate, exe)
            r.log("  xeno-dps: installed the meter in xc1de_boot.exe")
        except OSError as error:
            return r.end_step("link", started, False, f"Xeno DPS: {error}")"""


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"Unrecognized XC1DE setup code near {old.splitlines()[0]!r}")
    return text.replace(old, new)


def integration_edits(port_link=PORT_LINK):
    edits = [("from pathlib import Path\n", "from pathlib import Path\n\n" + IMPORT)]
    needle = '        payload["lift_flags"] = lean_flags\n    return _sha256_bytes'
    edits.append((needle, needle.replace(
        "    return", '    payload["xeno_dps"] = xeno_dps_port.fingerprint()\n    return')))
    edits.append((COPY_DLL, COPY_DLL.replace(
        "    for dll in cur_paths:\n", '    for dll in cur_paths:\n        if dll.name.lower() == "xc1de_rt.dll":\n            continue\n')))
    needle = '    if not exe.is_file():\n        return False\n    stamp = read_link_stamp'
    edits.append((needle, needle.replace("not exe.is_file()", "not exe.is_file() or not xeno_dps_port.matches(exe)")))
    needle = '    prev_link = manifest.get("link")\n    # Keep the exe'
    edits.append((needle, '''    prev_link = manifest.get("link")
    try:
        xeno_dps_port.verify_runtime(install, rtlib.parent / "xc1de_rt.dll")
    except (OSError, ValueError) as error:
        return r.end_step("link", started, False, f"Xeno DPS: {error}")
    # Keep the exe'''))
    edits.append((STOCK_LINK, port_link))
    return edits


def integration(stock, port_link=PORT_LINK):
    for old, new in integration_edits(port_link):
        stock = replace_once(stock, old, new)
    return stock


def legacy_links():
    native = Path(__file__).with_name('legacy_native_link.txt').read_text(encoding='utf-8')
    previous_argv = 'argv.extend(["-std=c++20", "-DXENO_DPS_XC1DE", str(xeno_dps_port.SOURCE), "-luser32", "-lgdi32"])'
    native_argv = 'argv.extend(["-std=c++20", "-DXENO_DPS_XC1DE", str(xeno_dps_port.SOURCE), "-DXENO_DPS_NATIVE_HOOKS",\n                         "-I" + str(xeno_dps_port.SOURCE.parent / "third_party"), "-luser32", "-lgdi32"])'
    dispatch = '            argv[argv.index(str(rtlib))] = str(xeno_dps_port.runtime_imports(install, zig))\n'
    return native, native.replace(dispatch, '').replace(native_argv, previous_argv)


def stock_setup(install):
    """Read a backup, accept a fresh setup, or reverse exact recognized edits."""
    for relative in ('xeno/backup/xc1de_setup.py', 'work/xeno-dps-xc1de-backup/xc1de_setup.py'):
        original = xeno_files.safe(install, install / relative)
        if original.is_file():
            return original.read_bytes()
    live = (install / 'app/engine/xc1de_setup.py').read_bytes()
    text = live.decode('utf-8').replace('\r\n', '\n')
    if IMPORT not in text:
        return live  # Fresh installations have no backup yet.
    for link in (PORT_LINK, *legacy_links()):
        candidate = text
        try:
            for old, new in reversed(integration_edits(link)):
                candidate = replace_once(candidate, new, old)
            if integration(candidate, link) != text:
                continue
            # A missing backup must not turn unknown modifications into stock.
            if hashlib.sha256(candidate.encode('utf-8')).hexdigest() != STOCK_SETUP_SHA256:
                continue
        except ValueError:
            continue
        if b'\r\n' in live:
            candidate = candidate.replace('\n', '\r\n')
        return candidate.encode('utf-8')
    raise ValueError('The setup backup is missing and the installed script has unknown edits. '
                     'Repair the setup files with the normal launcher before retrying; no mod files were changed.')


def save_setup_backup(install, stock, live):
    backup = install / 'xeno/backup'
    original = backup / 'xc1de_setup.py'
    if original.exists():
        if original.read_bytes() != stock:
            raise ValueError("The saved setup backup differs from the verified original.")
        return
    xeno_files.safe(install, backup)
    backup.mkdir(parents=True, exist_ok=True)
    replace_bytes(original, stock)
    # Uninstall rebuilds stock from the current selections; it only needs this
    # script, not another EXE or build-manifest copy.
    if live != stock:
        print('Recovered the missing setup backup from verified Xeno Combat Tools changes.')


def digest(path):
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def replace_bytes(path, contents):
    pending = path.with_name(f"{path.name}.xeno-dps-{os.getpid()}.tmp")
    try:
        pending.write_bytes(contents)
        os.replace(pending, path)
    finally:
        pending.unlink(missing_ok=True)


def validate_install(install):
    if (install / "PAYLOAD-VERSION").read_text(encoding="utf-8-sig").strip() != "0.0.4":
        raise ValueError("This port expects XC1DE NS2 Recomp 0.0.4.")
    stock_runtime = install / "app/runtime/xc1de_rt.dll"
    runtime = install / "xc1de_rt.dll"
    checksum = digest(runtime)
    if checksum != digest(stock_runtime):
        raise ValueError("The installed runtime must match the stock package DLL.")
    return checksum, runtime.stat().st_mtime_ns


def patched_setup(stock):
    decoded = stock.decode("utf-8")
    patched = integration(decoded.replace("\r\n", "\n"))
    if "\r\n" in decoded:
        patched = patched.replace("\n", "\r\n")
    return patched.encode("utf-8")


def deploy(install):
    validate_install(install)
    engine = install / "app/engine"
    setup = engine / "xc1de_setup.py"
    backup = install / "xeno/backup"
    original = backup / setup.name
    live = setup.read_bytes()
    if IMPORT.encode() in live.replace(b"\r\n", b"\n"):
        stock = stock_setup(install)
    else:
        stock = live
        if original.exists() and original.read_bytes() != stock:
            raise ValueError("The XC1DE setup script has changed since the saved original.")
    compiled = patched_setup(stock)
    compile(compiled, str(setup), "exec")
    if live != stock and live != compiled:
        raise ValueError('Restore the recognized prior integration before deploying the DLL loader.')
    save_setup_backup(install, stock, live)
    replace_bytes(engine / 'xeno_dps_port.py', (ROOT / 'installer/xc1de/xeno_dps_port.py').read_bytes())
    for name in LOADER_FILES:
        replace_bytes(engine / name, (SUPPORT / name).read_bytes())
    try:
        # The glyph renderer's DLL dependencies must be unloaded before setup
        # refreshes the media DLLs alongside the rebuilt executable.
        prompt_files = [engine / 'xeno_dps_prompt_hud.wilay', engine / 'xeno_dps_prompt_ps.rgba']
        if digest(install / 'xc1de_rt.dll') == PROMPT_RUNTIME_HASH and all(path.is_file() for path in prompt_files):
            print('Reusing verified native prompt artwork.')
        else:
            subprocess.run([sys.executable, "-B", str(Path(__file__).resolve()),
                            "--install", str(install), "--prepare-prompt-art-only"], check=True)
    except (OSError, subprocess.CalledProcessError) as error:
        print(f"Xeno Combat Tools could not prepare native prompt artwork: {error}")
    replace_bytes(setup, compiled)
    print(f"Xeno Combat Tools rebuild integration installed. Original setup and boot backup: {backup}")


def rebuild(install, setup):
    runtime_before = validate_install(install)
    env = os.environ.copy()
    env['XENO_RECOMP_BUILD_CACHE'] = str(ROOT / 'obj/recomp')
    subprocess.run([
        sys.executable, "-u", "-B", str(setup), "--repo", str(install / "app"),
        "--install", str(install), "--exefs", str(install / "exefs"), "--skip", "ingest,shaders,done",
    ], cwd=install, check=True, env=env)
    if validate_install(install) != runtime_before:
        raise ValueError("The runtime changed during the rebuild.")


def restore_runtime_copy(stock):
    # Setup normally refreshes media DLLs even when byte-identical. A loaded
    # dependency cannot be overwritten on Windows; removal needs no refresh
    # for matching files. Keep the normal repair for missing/different files.
    return replace_once(stock, COPY_DLL, COPY_DLL.replace('    for dll in cur_paths:\n', '''    for dll in cur_paths:
        if dll.name.lower() == "xc1de_rt.dll":
            continue
        destination = Path(install) / dll.name
        if destination.is_file() and dll.read_bytes() == destination.read_bytes():
            continue
'''))


def uninstall(install):
    xeno_files.progress(10, 'Checking the installed Combat Tools files')
    engine = install / "app/engine"
    setup = engine / "xc1de_setup.py"
    live = setup.read_bytes()
    if IMPORT.encode() not in live.replace(b"\r\n", b"\n"):
        print('@xeno-result already-removed', flush=True)
        print("Xeno Combat Tools is already uninstalled from this XC1DE game folder.")
        return
    stock = stock_setup(install)
    if live != patched_setup(stock):
        raise ValueError("The installed XC1DE integration has local changes.")

    payload_record = install / 'build/xeno-dps/payload.json'
    dll = install / 'xeno-combat-tools.dll'
    if dll.exists() and (not payload_record.is_file() or digest(dll) != json.loads(payload_record.read_text()).get('sha256')):
        raise ValueError('The DLL is not recorded as ours; uninstall will not delete it.')

    pin = install / 'xeno-combat-tools.dll.sha256'
    if pin.exists() and (pin.is_symlink() or not payload_record.is_file() or pin.read_text().strip().lower() != json.loads(payload_record.read_text()).get('sha256', '').lower()):
        raise ValueError('An unknown checksum file will not be deleted.')

    allowed = {'app/engine/' + Path(name).as_posix() for name in PORT_FILES} | {'app/engine/' + BCDEC.as_posix(), 'app/engine/xc1de_setup.py'}
    record = json.loads(payload_record.read_text()) if payload_record.is_file() else {}
    for name, expected in record.get('files', {}).items():
        if name not in allowed:
            raise ValueError('The ownership record contains an unexpected path.')
        path = xeno_files.safe(install, install / name)
        if path.is_file() and digest(path) != expected:
            raise ValueError(f'A mod file has external edits and will not be deleted: {name}')

    save_setup_backup(install, stock, live)
    xeno_files.progress(20, 'Restoring stock integration with your current cheat choices')

    # Relink the current cheat selection using the original setup logic. The
    # temporary copy excludes the DLL copy and installs the new EXE atomically.
    restore = restore_runtime_copy(stock.decode("utf-8").replace("\r\n", "\n"))
    restore = replace_once(restore, STOCK_LINK, '''    candidate = install / "build/xeno-dps-stock.candidate.exe"
    argv[-1] = str(candidate)
    if r.run(argv) != 0:
        return r.end_step("link", started, False, "the stock executable did not link")
    if not r.dry:
        clear_high_entropy_va(candidate)
        os.replace(candidate, exe)''')
    temporary = engine / f"xeno_dps_stock_{os.getpid()}.py"
    candidate = install / "build/xeno-dps-stock.candidate.exe"
    try:
        replace_bytes(temporary, restore.encode("utf-8"))
        rebuild(install, temporary)
        exe = install / "xc1de_boot.exe"
        marker = install / "build/xeno-dps/boot.sha256"
        if not exe.is_file() or (marker.is_file() and marker.read_text(encoding="ascii").strip() == digest(exe)):
            raise ValueError("The stock rebuild did not replace the meter executable.")
        replace_bytes(setup, stock)
        for name in PORT_FILES:
            (engine / name).unlink(missing_ok=True)
        (engine / BCDEC).unlink(missing_ok=True)
        marker.unlink(missing_ok=True)
        dll.unlink(missing_ok=True)
        pin.unlink(missing_ok=True)
        payload_record.unlink(missing_ok=True)
        (install / 'build/xeno-dps/loader.json').unlink(missing_ok=True)
    finally:
        candidate.unlink(missing_ok=True)
        temporary.unlink(missing_ok=True)
    xeno_files.progress(85, 'Removing owned mod files, settings and backups')
    xeno_files.cleanup(install, "recomp")
    xeno_files.progress(100, 'Removal complete')
    print("Xeno Combat Tools removed, stock executable rebuilt, and owned installer files cleaned up.")


def legacy_install(install):
    setup = install / 'app/engine/xc1de_setup.py'
    live = setup.read_text(encoding='utf-8').replace('\r\n', '\n')
    if IMPORT not in live:
        return False
    stock = stock_setup(install).decode('utf-8').replace('\r\n', '\n')
    if live == integration(stock):
        return False
    known = [integration(stock, link) for link in legacy_links()]
    if live not in known:
        raise ValueError('The setup has unrecognized edits. Other integrations will not be overwritten.')
    marker = install / 'build/xeno-dps/boot.sha256'
    if not marker.is_file() or marker.read_text().strip() != digest(install / 'xc1de_boot.exe'):
        raise ValueError('The old executable has unrecognized changes; refusing to restore over other mods.')
    owned = json.loads(Path(__file__).with_name('legacy_owned.json').read_text())
    allowed = {Path(name).as_posix() for name in PORT_FILES} | {BCDEC.as_posix()}
    for name, accepted in owned.items():
        if name not in allowed:
            raise ValueError('The legacy ownership manifest contains an unexpected path.')
        path = install / 'app/engine' / name
        if path.is_symlink() or not path.resolve().is_relative_to((install / 'app/engine').resolve()):
            raise ValueError('A legacy mod-owned path is redirected; nothing will be removed.')
        if path.is_file() and digest(path) not in accepted:
            raise ValueError(f'An old mod-owned file has unknown edits: {name}. Nothing will be removed.')
    return True


def restore_prior_stock(install):
    stock = stock_setup(install)
    save_setup_backup(install, stock, (install / 'app/engine/xc1de_setup.py').read_bytes())
    script = restore_runtime_copy(stock.decode('utf-8').replace('\r\n', '\n'))
    script = replace_once(script, STOCK_LINK, '''    candidate = install / "build/xeno-dps-stock.candidate.exe"
    argv[-1] = str(candidate)
    if r.run(argv) != 0:
        return r.end_step("link", started, False, "the stock executable did not link")
    if not r.dry:
        clear_high_entropy_va(candidate)
        os.replace(candidate, exe)''')
    temporary = install / 'app/engine/xeno_restore_prior.py'
    try:
        replace_bytes(temporary, script.encode('utf-8'))
        rebuild(install, temporary)
    finally:
        temporary.unlink(missing_ok=True)
    replace_bytes(install / 'app/engine/xc1de_setup.py', stock)
    for name in json.loads(Path(__file__).with_name('legacy_owned.json').read_text()):
        (install / 'app/engine' / name).unlink(missing_ok=True)
    (install / 'build/xeno-dps/boot.sha256').unlink(missing_ok=True)
    print('Restored stock integration with current other-mod/cheat selections; removed only verified old mod sources.')


def install_loadable(install, mod_only=False):
    xeno_files.progress(10, 'Checking the game and existing installation')
    sys.path.insert(0, str(SUPPORT))
    from xeno_dll import prepare_dll, install_dll, loader_fingerprint
    validate_install(install)
    if subprocess.run(['powershell.exe', '-NoProfile', '-Command',
        'if (Get-Process xc1de_boot -ErrorAction SilentlyContinue) { exit 1 }']).returncode:
        raise ValueError('Close the recomp game before updating the mod.')
    for relative in ('app/engine', 'build/xeno-dps', 'xeno'):
        path = install / relative
        if path.exists() and path.resolve() != path.absolute():
            raise ValueError(f'Redirected integration path is not allowed: {path}')
    prior_is_legacy = legacy_install(install)
    work = install / 'build/xeno-dps'
    work.mkdir(parents=True, exist_ok=True)
    record_path = work / 'payload.json'
    previous = json.loads(record_path.read_text()) if record_path.is_file() else {}
    allowed_support = {'app/engine/' + Path(name).as_posix() for name in PORT_FILES} | {'app/engine/' + BCDEC.as_posix(), 'app/engine/xc1de_setup.py'}
    for name, expected in previous.get('files', {}).items():
        if name not in allowed_support:
            raise ValueError('The ownership record contains an unexpected path.')
        path = install / name
        if path.is_symlink() or not path.resolve().is_relative_to(install.resolve()):
            raise ValueError('A recorded source path is redirected.')
        if path.is_file() and digest(path) != expected:
            raise ValueError(f'A recorded mod file has external edits: {name}. It will not be overwritten.')
    new_helper = install / 'app/engine/xeno_dll.py'
    if new_helper.exists() and 'app/engine/xeno_dll.py' not in previous.get('files', {}):
        raise ValueError('An unrecorded file occupies xeno_dll.py; it will not be overwritten.')
    dll = install / 'xeno-combat-tools.dll'
    pin = install / 'xeno-combat-tools.dll.sha256'
    if pin.exists() and (pin.is_symlink() or not previous.get('sha256') or pin.read_text().strip().lower() != previous['sha256'].lower()):
        raise ValueError('An unrecorded checksum occupies our filename; no files were changed.')
    if dll.exists() and (dll.is_symlink() or digest(dll) != previous.get('sha256')):
        raise ValueError('An unrecorded DLL already occupies our filename; no files were changed.')
    include = install / 'app/third_party/nxrecomp/recomp/include'
    zig = install / 'app/tools/build/zig/zig.exe'
    before = digest(install / 'xc1de_boot.exe')
    loader_record = work / 'loader.json'
    boot_record = work / 'boot.sha256'
    saved_loader = json.loads(loader_record.read_text()) if loader_record.is_file() else {}
    contract = saved_loader.get('fingerprint', [])
    stable_loader = not prior_is_legacy and isinstance(contract, list) and len(contract) in (1, 4) and \
        contract[0] == loader_fingerprint('Recomp', include) and saved_loader.get('exe') == before and \
        boot_record.is_file() and boot_record.read_text().strip() == before
    candidate = work / 'payload-candidate/xeno-combat-tools.dll'
    xeno_files.progress(25, 'Checking the prebuilt mod DLL' if (ROOT / 'installer/payloads').exists() else 'Building the development mod DLL')
    prepare_dll('Recomp', zig, include, candidate, build_directory=ROOT / 'obj/recomp/payload')
    xeno_files.progress(35, 'Preparing a temporary rollback copy')
    # Scope snapshots to explicit integration files; never traverse the mods,
    # saves, runtime DLLs or global settings directories.
    names = ['app/engine/xc1de_setup.py', 'xc1de_boot.exe', 'build/install-manifest.json', 'build/link-stamp.json',
        'build/xeno-dps/boot.sha256', 'build/xeno-dps/loader.json', 'build/xeno-dps/payload.json', 'xeno-combat-tools.dll', 'xeno-combat-tools.dll.sha256']
    if stable_loader:
        names = [name for name in names if name not in ('xc1de_boot.exe', 'build/install-manifest.json', 'build/link-stamp.json')]
    names += ['app/engine/' + str(name) for name in PORT_FILES] + ['app/engine/' + str(BCDEC)]
    snapshot = install / 'xeno/rollback' / datetime.now().strftime('%Y%m%d-%H%M%S-%f')
    snapshot.mkdir(parents=True)
    saved = {}
    for name in names:
        path = install / name
        if path.is_symlink() or not path.resolve().is_relative_to(install.resolve()):
            raise ValueError(f'Unsafe owned integration path: {name}')
        saved[name] = digest(path) if path.is_file() else None
        if saved[name]:
            dest = snapshot / name
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(path, dest)
    (snapshot / 'manifest.json').write_text(json.dumps(saved, indent=2))
    try:
        if prior_is_legacy:
            if mod_only: raise ValueError('This installation needs its one-time loader upgrade first.')
            restore_prior_stock(install)
        deploy(install)
        current = {'app/engine/' + name for name in DEPLOY_FILES} | {'app/engine/xc1de_setup.py'}
        for name in previous.get('files', {}):
            if name not in current:
                (install / name).unlink(missing_ok=True)
        # Import the installed adapter only after copying all of its support files.
        import importlib.util
        spec = importlib.util.spec_from_file_location('xeno_current_port', install / 'app/engine/xeno_dps_port.py')
        port = importlib.util.module_from_spec(spec); spec.loader.exec_module(port)
        compatible = port.matches(install / 'xc1de_boot.exe')
        if stable_loader and not compatible:
            raise ValueError('The loader changed during this DLL-only update; no executable rebuild was attempted. Retry with the game closed.')
        if mod_only and not compatible:
            raise ValueError('Installed loader/sites differ; a one-time game relink is required.')
        if not compatible:
            xeno_files.progress(40, 'Preparing the game loader')
            rebuild(install, install / 'app/engine/xc1de_setup.py')
        else:
            xeno_files.progress(80, 'Existing loader is compatible; keeping the executable')
        xeno_files.progress(85, 'Installing the mod DLL')
        install_dll(candidate, install, previous.get('sha256'))
        record = {'sha256': digest(dll), 'target': 'Recomp', 'loader': loader_fingerprint('Recomp', include),
                  'files': {name: digest(install / name) for name in sorted(current) if (install / name).is_file()}}
        replace_bytes(record_path, (json.dumps(record, indent=2) + '\n').encode())
        if compatible and digest(install / 'xc1de_boot.exe') != before:
            raise ValueError('DLL-only update unexpectedly changed the executable.')
        print('DLL-only update; game EXE unchanged.' if compatible else 'One-time DLL loader installed; future compatible updates replace only the mod DLL.')
    except BaseException:
        # Restore only our explicit files. Do not restore or edit other mods/settings.
        for name, expected in saved.items():
            path = install / name
            if expected is not None and path.is_file() and digest(path) == expected:
                continue
            if expected is None:
                path.unlink(missing_ok=True)
            else:
                replace_bytes(path, (snapshot / name).read_bytes())
        print(f'Upgrade failed; prior owned integration restored from {snapshot}', file=sys.stderr)
        raise
    xeno_files.progress(95, 'Saving preferences and cleaning temporary files')
    xeno_files.settings(install, 'recomp')
    for relative in ('third_party/nxrt', 'third_party/bcdec', 'third_party/monado'):
        xeno_files.empty_dirs(install, install / 'app/engine' / relative)
    old_backup = install / 'work/xeno-dps-xc1de-backup'
    old_script = xeno_files.safe(install, old_backup / 'xc1de_setup.py')
    new_script = install / 'xeno/backup/xc1de_setup.py'
    if old_script.is_file() and old_script.read_bytes() == new_script.read_bytes():
        old_script.unlink()
        xeno_files.empty_dirs(install, old_backup)
        try:
            (install / 'work').rmdir()
        except OSError:
            pass
    # This directory was created for this transaction only. Keep it on failure
    # for recovery, but do not accumulate full EXE/source copies after success.
    try:
        parent = (install / 'xeno/rollback').resolve()
        if snapshot.is_symlink() or snapshot.resolve().parent != parent:
            raise ValueError('The temporary rollback directory moved; it was not removed.')
        shutil.rmtree(snapshot)
        try:
            parent.rmdir()  # Leave earlier failed/retained snapshots alone.
        except OSError:
            pass
    except (OSError, ValueError) as error:
        print(f'Installed successfully; temporary rollback files remain at {snapshot}: {error}')
    xeno_files.progress(100, 'Installation complete')


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--install", type=Path, required=True)
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--uninstall", action="store_true")
    action.add_argument("--deploy-only", action="store_true")
    action.add_argument("--update-mod-only", action="store_true")
    action.add_argument("--prepare-prompt-art-only", action="store_true", help=argparse.SUPPRESS)
    args = parser.parse_args()
    try:
        with xeno_files.heartbeat():
            install = args.install.resolve(strict=True)
            if (install / 'cheats/native-tools.json').is_file() and not args.prepare_prompt_art_only:
                raise ValueError('An external native-tools manager owns this game executable. Use that manager to update or remove Combat Tools so other modules are preserved.')
            if args.prepare_prompt_art_only:
                validate_install(install)
                prepare_prompt_art(install, install / "app/engine")
            elif args.uninstall:
                if legacy_install(install):
                    restore_prior_stock(install)
                    xeno_files.cleanup(install, "recomp")
                else:
                    uninstall(install)
            else:
                if args.deploy_only:
                    deploy(install)
                else:
                    install_loadable(install, args.update_mod_only)
                    print("Installed loadable Xeno Combat Tools. Use the normal launcher.")
    except (OSError, ValueError, subprocess.CalledProcessError, zlib.error, configparser.Error) as error:
        parser.exit(1, f"{error}\n")
