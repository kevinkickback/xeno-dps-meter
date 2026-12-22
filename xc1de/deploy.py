# SPDX-License-Identifier: GPL-3.0-or-later
"""Install the source-level Xeno DPS hook into an existing XC1DE 0.0.4 setup."""

import argparse
import hashlib
import os
from pathlib import Path
import shutil


ROOT = Path(__file__).resolve().parent.parent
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
            argv[argv.index("@" + str(rsp))] = "@" + str(port_rsp)
            argv[argv.index(str(stub))] = str(port_stub)
            argv[-1] = str(candidate)
            argv.extend(["-std=c++20", "-DXENO_DPS_XC1DE", str(xeno_dps_port.SOURCE), "-luser32", "-lgdi32"])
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


def deploy(install):
    if (install / "PAYLOAD-VERSION").read_text(encoding="utf-8-sig").strip() != "0.0.4":
        raise ValueError("This port expects XC1DE NS2 Recomp 0.0.4.")
    engine = install / "app/engine"
    setup = engine / "xc1de_setup.py"
    stock_runtime = install / "app/runtime/xc1de_rt.dll"
    if digest(install / "xc1de_rt.dll") != digest(stock_runtime):
        raise ValueError("The installed runtime must match the stock package DLL.")
    backup = install / "work/xeno-dps-xc1de-backup"
    original = backup / setup.name
    live = setup.read_bytes()
    if IMPORT.encode() in live.replace(b"\r\n", b"\n"):
        stock = original.read_bytes()
    else:
        stock = live
        if original.exists() and original.read_bytes() != stock:
            raise ValueError("The XC1DE setup script has changed since the saved original.")
    decoded = stock.decode("utf-8")
    patched = integration(decoded.replace("\r\n", "\n"))
    if "\r\n" in decoded:
        patched = patched.replace("\n", "\r\n")
    compile(patched, str(setup), "exec")
    compiled = patched.encode("utf-8")
    if live != stock and live != compiled:
        raise ValueError("The installed XC1DE integration has local changes.")
    if not original.exists():
        backup.mkdir(parents=True, exist_ok=True)
        for path in (setup, install / "xc1de_boot.exe", install / "build/install-manifest.json"):
            shutil.copy2(path, backup / path.name)
    for source, target in (
        (ROOT / "xc1de/xeno_dps_port.py", "xeno_dps_port.py"),
        (ROOT / "xeno_dps_signatures.py", "xeno_dps_signatures.py"),
        (ROOT / "monado_dps.cpp", "xeno_dps_meter.cpp"),
    ):
        replace_bytes(engine / target, source.read_bytes())
    replace_bytes(setup, compiled)
    print(f"Xeno DPS rebuild integration installed. Original setup and boot backup: {backup}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--install", type=Path, required=True)
    args = parser.parse_args()
    try:
        deploy(args.install.resolve(strict=True))
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
