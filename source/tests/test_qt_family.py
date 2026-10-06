"""Reject incomplete, mixed-version and wrong-architecture Qt fixtures."""
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main() -> None:
    build = (ROOT / 'build').resolve()
    qt = ROOT.parent / '_ThirdParty/Qt'
    baseline = qt / '5.12.5/msvc2017_64/bin'
    checker = build / 'tests/compatibility.exe'
    plugin = build / 'out/CharacterCreatorChineseHook.dll'
    with tempfile.TemporaryDirectory(prefix='qt-family-', dir=build) as temporary:
        fixture = Path(temporary).resolve()
        assert fixture.is_relative_to(build)
        for module in ('Core', 'Gui', 'Widgets', 'Qml', 'Quick', 'QuickWidgets'):
            shutil.copy2(baseline / f'Qt5{module}.dll', fixture)
        target = fixture / 'Qt5QuickWidgets.dll'
        target.unlink()
        subprocess.run([checker, plugin, fixture, 'reject'], check=True)
        print('PASS: missing Qt component')
        shutil.copy2(qt / '5.15.2/msvc2019_64/bin/Qt5QuickWidgets.dll', target)
        subprocess.run([checker, plugin, fixture, 'reject'], check=True)
        print('PASS: mixed Qt component versions')
        shutil.copy2(baseline / target.name, target)
        with target.open('r+b') as file:
            file.seek(0x3C)
            nt_offset = struct.unpack('<I', file.read(4))[0]
            file.seek(nt_offset + 4)
            file.write(struct.pack('<H', 0x14C))
        subprocess.run([checker, plugin, fixture, 'reject'], check=True)
        print('PASS: wrong Qt architecture')


if __name__ == '__main__':
    main()
