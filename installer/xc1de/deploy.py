# SPDX-License-Identifier: GPL-3.0-or-later
"""Install the source-level Xeno DPS hook into an existing XC1DE 0.0.4 setup."""

import argparse
import configparser
import ctypes
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import struct
import sys
import zlib


ROOT = Path(__file__).resolve().parents[2]
PORT_FILES = ("xeno_dps_port.py", "xeno_dps_signatures.py", "xeno_dps_meter.cpp",
              "xeno_dps_prompt_hud.wilay", "xeno_dps_prompt_ps.rgba",
              "xeno_hook_build.py", "xeno_hook_sites.def", "xeno_hook_words.json", "xeno_hooks.h",
              "third_party/nxrt/hooks.h", "third_party/nxrt/hooks.cpp", "third_party/nxrt/abi.h",
              "third_party/nxrt/log.h", "third_party/nxrt/NOTICE.md")
BCDEC = Path("third_party/bcdec/bcdec.h")
PROMPT_RUNTIME_HASH = "0602eff77496d3dff20cc02dcf5063bc096dc109c8f4343744d0e6afabee6164"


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
            argv.extend(["-std=c++20", "-DXENO_DPS_XC1DE", str(xeno_dps_port.SOURCE), "-DXENO_DPS_NATIVE_HOOKS",
                         "-I" + str(xeno_dps_port.SOURCE.parent / "third_party"), "-luser32", "-lgdi32"])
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


def integration(stock):
    setup = replace_once(stock, "from pathlib import Path\n", "from pathlib import Path\n\n" + IMPORT)
    needle = '        payload["lift_flags"] = lean_flags\n    return _sha256_bytes'
    setup = replace_once(setup, needle, needle.replace(
        "    return", '    payload["xeno_dps"] = xeno_dps_port.fingerprint()\n    return'))
    setup = replace_once(setup, COPY_DLL, COPY_DLL.replace(
        "    for dll in cur_paths:\n", '    for dll in cur_paths:\n        if dll.name.lower() == "xc1de_rt.dll":\n            continue\n'))
    needle = '    if not exe.is_file():\n        return False\n    stamp = read_link_stamp'
    setup = replace_once(setup, needle, needle.replace("not exe.is_file()", "not exe.is_file() or not xeno_dps_port.matches(exe)"))
    needle = '    prev_link = manifest.get("link")\n    # Keep the exe'
    setup = replace_once(setup, needle, '''    prev_link = manifest.get("link")
    try:
        xeno_dps_port.verify_runtime(install, rtlib.parent / "xc1de_rt.dll")
    except (OSError, ValueError) as error:
        return r.end_step("link", started, False, f"Xeno DPS: {error}")
    # Keep the exe''')
    return replace_once(setup, STOCK_LINK, PORT_LINK)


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
    backup = install / "work/xeno-dps-xc1de-backup"
    original = backup / setup.name
    live = setup.read_bytes()
    if IMPORT.encode() in live.replace(b"\r\n", b"\n"):
        stock = original.read_bytes()
    else:
        stock = live
        if original.exists() and original.read_bytes() != stock:
            raise ValueError("The XC1DE setup script has changed since the saved original.")
    compiled = patched_setup(stock)
    compile(compiled, str(setup), "exec")
    if live != stock and live != compiled:
        previous_argv = 'argv.extend(["-std=c++20", "-DXENO_DPS_XC1DE", str(xeno_dps_port.SOURCE), "-luser32", "-lgdi32"])'
        upgraded_argv = 'argv.extend(["-std=c++20", "-DXENO_DPS_XC1DE", str(xeno_dps_port.SOURCE), "-DXENO_DPS_NATIVE_HOOKS",\n                         "-I" + str(xeno_dps_port.SOURCE.parent / "third_party"), "-luser32", "-lgdi32"])'
        dispatch_line = '            argv[argv.index(str(rtlib))] = str(xeno_dps_port.runtime_imports(install, zig))\n'
        prior_native = compiled.decode('utf-8').replace('\r\n', '\n').replace(dispatch_line, '')
        prior_direct = prior_native.replace(upgraded_argv, previous_argv)
        if live.decode('utf-8').replace('\r\n', '\n') not in (prior_native, prior_direct):
            raise ValueError("The installed XC1DE integration has local changes.")
        prior_backup = backup / 'xc1de_setup.before-native-hooks.py'
        if not prior_backup.exists():
            replace_bytes(prior_backup, live)
    if not original.exists():
        backup.mkdir(parents=True, exist_ok=True)
        for path in (setup, install / "xc1de_boot.exe", install / "build/install-manifest.json"):
            shutil.copy2(path, backup / path.name)
    for source, target in (
        (ROOT / "installer/xc1de/xeno_dps_port.py", "xeno_dps_port.py"),
        (ROOT / "src/xeno_dps_signatures.py", "xeno_dps_signatures.py"),
        (ROOT / "src/xeno_dps.cpp", "xeno_dps_meter.cpp"),
    ):
        replace_bytes(engine / target, source.read_bytes())
    for name in ('xeno_hook_build.py', 'xeno_hook_sites.def', 'xeno_hook_words.json', 'xeno_hooks.h'):
        replace_bytes(engine / name, (ROOT / 'src' / name).read_bytes())
    for source in (ROOT / 'src/third_party/nxrt').glob('*'):
        dest = engine / 'third_party/nxrt' / source.name
        dest.parent.mkdir(parents=True, exist_ok=True)
        replace_bytes(dest, source.read_bytes())
    (engine / BCDEC).parent.mkdir(parents=True, exist_ok=True)
    replace_bytes(engine / BCDEC, (ROOT / "src" / BCDEC).read_bytes())
    try:
        # The glyph renderer's DLL dependencies must be unloaded before setup
        # refreshes the media DLLs alongside the rebuilt executable.
        subprocess.run([sys.executable, "-B", str(Path(__file__).resolve()),
                        "--install", str(install), "--prepare-prompt-art-only"], check=True)
    except (OSError, subprocess.CalledProcessError) as error:
        print(f"Xeno Combat Tools could not prepare native prompt artwork: {error}")
    replace_bytes(setup, compiled)
    print(f"Xeno Combat Tools rebuild integration installed. Original setup and boot backup: {backup}")


def rebuild(install, setup):
    runtime_before = validate_install(install)
    subprocess.run([
        sys.executable, "-u", "-B", str(setup), "--repo", str(install / "app"),
        "--install", str(install), "--exefs", str(install / "exefs"), "--skip", "ingest,shaders,done",
    ], cwd=install, check=True)
    if validate_install(install) != runtime_before:
        raise ValueError("The runtime changed during the rebuild.")


def uninstall(install):
    engine = install / "app/engine"
    setup = engine / "xc1de_setup.py"
    live = setup.read_bytes()
    if IMPORT.encode() not in live.replace(b"\r\n", b"\n"):
        print("Xeno Combat Tools is already uninstalled from this XC1DE game folder.")
        return
    original = install / "work/xeno-dps-xc1de-backup" / setup.name
    stock = original.read_bytes()
    if live != patched_setup(stock):
        raise ValueError("The installed XC1DE integration has local changes.")

    # Relink the current cheat selection using the original setup logic. The
    # temporary copy excludes the DLL copy and installs the new EXE atomically.
    restore = replace_once(stock.decode("utf-8").replace("\r\n", "\n"), COPY_DLL, COPY_DLL.replace(
        "    for dll in cur_paths:\n", '    for dll in cur_paths:\n        if dll.name.lower() == "xc1de_rt.dll":\n            continue\n'))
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
    finally:
        candidate.unlink(missing_ok=True)
        temporary.unlink(missing_ok=True)
    print("Xeno Combat Tools removed and the stock XC1DE executable rebuilt with the current cheat settings.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--install", type=Path, required=True)
    action = parser.add_mutually_exclusive_group()
    action.add_argument("--uninstall", action="store_true")
    action.add_argument("--deploy-only", action="store_true")
    action.add_argument("--prepare-prompt-art-only", action="store_true", help=argparse.SUPPRESS)
    args = parser.parse_args()
    try:
        install = args.install.resolve(strict=True)
        if args.prepare_prompt_art_only:
            validate_install(install)
            prepare_prompt_art(install, install / "app/engine")
        elif args.uninstall:
            uninstall(install)
        else:
            deploy(install)
            if not args.deploy_only:
                rebuild(install, install / "app/engine/xc1de_setup.py")
                print("Installed Xeno Combat Tools for XC1DE. Use the normal launcher and F8 to show or hide the meter.")
    except (OSError, ValueError, subprocess.CalledProcessError, zlib.error, configparser.Error) as error:
        parser.exit(1, f"{error}\n")
