"""Exercise actual launcher injection in an isolated Qt host on both runtimes."""
from __future__ import annotations

import os
from pathlib import Path
import shutil
import subprocess
import time

ROOT = Path(__file__).resolve().parents[2]


def main() -> None:
    fixture = ROOT / "build/launcher-smoke"
    plugin = fixture / "ChineseLauncher"
    plugin.mkdir(parents=True, exist_ok=True)
    shutil.copytree(ROOT / "build/out", plugin, dirs_exist_ok=True)
    for version, toolchain in (("5.12.5", "msvc2017_64"), ("5.15.2", "msvc2019_64")):
        qt = ROOT.parent / "_ThirdParty/Qt" / version / toolchain
        for module in ("Core", "Gui", "Widgets", "Qml", "Quick", "QuickWidgets"):
            shutil.copy2(qt / "bin" / f"Qt5{module}.dll", fixture)
        result = fixture / f"result-{version}.txt"
        if result.exists():
            result.unlink()
        environment = dict(os.environ, QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
                           QT_QPA_FONTDIR=str(Path(os.environ["WINDIR"]) / "Fonts"),
                           QT_QPA_PLATFORM_PLUGIN_PATH=str(qt / "plugins/platforms"),
                           QML2_IMPORT_PATH=str(qt / "qml"),
                           APPDATA=str(fixture / "config"))
        environment["PATH"] = str(qt / "bin") + os.pathsep + environment["PATH"]
        launcher = subprocess.Popen([str(plugin / "CharacterCreatorChineseLauncher.exe"),
                                     str(result)], cwd=fixture, env=environment)
        try:
            launcher.wait(timeout=40)
            deadline = time.monotonic() + 15
            while not result.exists() and time.monotonic() < deadline:
                time.sleep(0.1)
            assert launcher.returncode == 0, launcher.returncode
            assert result.read_text(encoding="utf-8") == "PASS", version
            print(f"PASS: actual launcher/DLL, QML model/toggle and full-height content rendering on Qt {version}")
        finally:
            if launcher.poll() is None:
                launcher.kill()  # Only the test's own launcher, never a user process.
                launcher.wait()


if __name__ == "__main__":
    main()
