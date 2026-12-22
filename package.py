# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the source-only Party DPS release archive from an explicit file list."""

from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo


FILES = (
    "README.md",
    "UPSTREAM_PROPOSAL.md",
    "LICENSE",
    "Install Party DPS.cmd",
    "Uninstall Party DPS.cmd",
    "Manage Xeno DPS.ps1",
    "Install Monado DPS.ps1",
    "build.py",
    "xeno_dps_signatures.py",
    "monado_dps.cpp",
    "BB7B2F62784F5FAA.txt",
    "DPS All Stats Preview.png",
    "DPS Roster Preview.png",
    "xc1de/README.md",
    "xc1de/deploy.py",
    "xc1de/xeno_dps_port.py",
)


if __name__ == "__main__":
    root = Path(__file__).resolve().parent
    folder = "Xeno-DPS-Meter-0.2.0"
    destination = root / "dist" / f"{folder}.zip"
    contents = [(name, (root / name).read_bytes()) for name in FILES]
    destination.parent.mkdir(exist_ok=True)
    with ZipFile(destination, "w", ZIP_DEFLATED) as archive:
        for name, data in contents:
            entry = ZipInfo(f"{folder}/{name}", (2026, 1, 1, 0, 0, 0))
            archive.writestr(entry, data, compress_type=ZIP_DEFLATED)
    print(destination)
