"""Ensure standalone installers cannot replace an externally managed game host."""
import argparse
from pathlib import Path
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--install', type=Path, required=True)
    parser.add_argument('--monado-package', type=Path, required=True)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    python = args.install / 'app/tools/python/python.exe'
    parent = root / 'obj/external-host-checks'
    parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=parent) as temporary:
        game = Path(temporary)
        (game / 'cheats').mkdir()
        marker = game / 'cheats/native-tools.json'
        marker.write_text('{}')
        commands = [
            [str(python), '-B', str(root / 'installer/xc1de/deploy.py'),
             '--install', str(game), *flags]
            for flags in ([], ['--uninstall'], ['--update-mod-only'])
        ]
        for flags in ([], ['-Uninstall'], ['-UpdateModOnly']):
            commands.append(['powershell.exe', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
                             str(root / 'installer/monado-next/Install Monado Combat Tools.ps1'),
                             '-InstallDirectory', str(game), '-PackageDirectory', str(args.monado_package), *flags])
        for command in commands:
            result = subprocess.run(command, capture_output=True, text=True)
            assert result.returncode and 'external native-tools manager' in result.stdout + result.stderr, result.stdout + result.stderr
        assert marker.read_text() == '{}'
        assert sorted(str(p.relative_to(game)) for p in game.rglob('*')) == ['cheats', 'cheats\\native-tools.json']
    print('PASS: both standalone installers refuse install/update/uninstall over an external host without changing it')


if __name__ == '__main__':
    main()
