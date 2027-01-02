# SPDX-License-Identifier: GPL-3.0-or-later
"""Check native-site build contracts and the real runtime's import ABI."""
import argparse
import json
from pathlib import Path
import sys
import tempfile
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'src'))
import xeno_hook_build as hooks


def expect_failure(callback):
    try:
        callback()
    except ValueError:
        return
    raise AssertionError('Invalid hook input was accepted.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--install', type=Path, required=True)
    args = parser.parse_args()
    if not __debug__:
        raise SystemExit('Build checks require assertions.')
    install = args.install.resolve(strict=True)
    monado = hooks.declarations('Monado')
    recomp = hooks.declarations('Recomp')
    assert len(monado) == len(recomp) == 53
    expected = json.loads((ROOT / 'src/xeno_hook_words.json').read_text())
    assert {hex(a) for _, a, _ in monado + recomp} == expected.keys()
    expect_failure(lambda: hooks.declarations('Unknown'))
    parent = ROOT / 'obj/control-checks'
    parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='hook-build-', dir=parent) as folder:
        temp = Path(folder)
        path = temp / 'c_0000.cpp'
        path.write_text('nx_site_inline(c, 0x7100000000ULL);')
        fixture = [('inline', 0x7100000000, 'Fixture')]
        hooks.validate_sites(temp, fixture)
        path.write_text(path.read_text() * 2)
        expect_failure(lambda: hooks.validate_sites(temp, fixture))
        path.write_text('MonadoDpsController(c);')
        expect_failure(lambda: hooks.validate_sites(temp, fixture))
        runtime = install / 'xc1de_rt.dll'
        library = hooks.bridge_import_library(runtime, install / 'app/tools/build/zig/zig.exe', temp)
        definition = library.with_suffix('.def').read_text()
        exports = hooks.runtime_exports(runtime)
        assert not any(name in definition for name in ('nx_hook_entry', 'nx_site_inline', 'nx_site_midhook'))
        assert 'nx_fn_flat DATA\n' in definition and 'nx_fn_flat_n DATA\n' in definition
        assert len(definition.splitlines()[2:]) == len(exports) - 3
        # A wrong word must stop before any lift/build output is created.
        (temp / 'xeno_hook_sites.def').write_text('XENO_SITE(Inline, 0x710061c96c, Fixture, Both)\n')
        (temp / 'xeno_hook_words.json').write_text('{"0x710061c96c":"00000000"}')
        with patch.object(hooks, 'ROOT', temp):
            expect_failure(lambda: hooks.prepare_sites(install / 'exefs/main', install / 'build/lift/main',
                install / 'app/xc1de/sites/sites-main.txt', temp / 'rejected', 'Recomp', 'xc1dens2'))
        assert not (temp / 'rejected').exists()
    print('PASS: native site manifests, duplicate/legacy rejection, instruction guards and runtime import-library DATA ABI')


if __name__ == '__main__':
    main()
