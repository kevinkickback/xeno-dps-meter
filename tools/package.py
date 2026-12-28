# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the source-only Xeno Combat Tools release archive from an explicit file list."""

import argparse
from pathlib import Path
import re
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo


FILES = (
    "LICENSE",
    "Install Xeno Combat Tools.cmd",
    "Uninstall Xeno Combat Tools.cmd",
    "docs/README.md",
    "docs/images/header.png",
    "docs/installation.md",
    "docs/dll-mod.md",
    "installer/Manage Xeno Combat Tools.ps1",
    "installer/Progress.ps1",
    "installer/xeno_files.py",
    "installer/monado-next/Install Monado Combat Tools.ps1",
    "installer/monado-next/build.py",
    "installer/monado-next/BB7B2F62784F5FAA.txt",
    "installer/xc1de/deploy.py",
    "installer/xc1de/legacy_native_link.txt",
    "installer/xc1de/legacy_owned.json",
    "installer/xc1de/xeno_dps_port.py",
    "src/xeno_hook_build.py",
    "src/xeno_hook_sites.def",
    "src/xeno_hook_words.json",
    "src/xeno_hooks.h",
    "src/xeno_dll_build.py",
    "src/third_party/monado/prompts.py",
    "src/third_party/monado/key_prompts.h",
    "src/third_party/monado/NOTICE.md",
    "src/xeno_mod_api.h",
    "src/xeno_loader.cpp",
    "src/xeno_payload.cpp",
    "src/xeno_hook_contract.h",
    "src/third_party/nxrt/hooks.h",
    "src/third_party/nxrt/hooks.cpp",
    "src/third_party/nxrt/abi.h",
    "src/third_party/nxrt/log.h",
    "src/third_party/nxrt/NOTICE.md",
    "src/xeno_dps_signatures.py",
    "src/xeno_dps.cpp",
    "src/third_party/bcdec/bcdec.h",
)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True, help="Release version, without the v prefix")
    args = parser.parse_args()
    if not re.fullmatch(r"(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)", args.version):
        parser.error("--version must use MAJOR.MINOR.PATCH")

    root = Path(__file__).resolve().parents[1]
    folder = f"Xeno-Combat-Tools-{args.version}"
    destination = root / "dist" / f"{folder}.zip"
    contents = []
    for name in FILES:
        path = root / name
        if path.resolve(strict=True) != path:
            raise ValueError(f"Release input must be a regular file: {name}")
        contents.append((name, path.read_bytes()))
    destination.parent.mkdir(exist_ok=True)
    with ZipFile(destination, "w", ZIP_DEFLATED) as archive:
        for name, data in contents:
            entry = ZipInfo(f"{folder}/{name}", (2026, 1, 1, 0, 0, 0))
            archive.writestr(entry, data, compress_type=ZIP_DEFLATED)
    print(destination)
