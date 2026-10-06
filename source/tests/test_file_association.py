"""Exercise .ccProject association in the installer's isolated HKCU test tree."""

from __future__ import annotations

import ctypes
from ctypes import wintypes
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import time
import winreg


ROOT = Path(__file__).resolve().parents[2]
BASE = r"Software\CharacterCreatorChinese\InstallerTests\Classes"
EXT = BASE + r"\.ccProject"
PROG = BASE + r"\CharacterCreatorChinese.Project"
HOST = Path(r"C:\Program Files\Reallusion\Character Creator 5\Bin64")


def value(key: str, name: str = "") -> str | None:
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key) as handle:
            return winreg.QueryValueEx(handle, name)[0]
    except FileNotFoundError:
        return None


def set_value(key: str, text: str, name: str = "") -> None:
    assert key.startswith(BASE + "\\")
    with winreg.CreateKey(winreg.HKEY_CURRENT_USER, key) as handle:
        winreg.SetValueEx(handle, name, 0, winreg.REG_SZ, text)


def clear_extension() -> None:
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, EXT, 0, winreg.KEY_SET_VALUE) as handle:
        winreg.DeleteValue(handle, "FixtureMarker")
        if value(EXT) is not None:
            winreg.DeleteValue(handle, "")
    winreg.DeleteKey(winreg.HKEY_CURRENT_USER, EXT)


def check_arguments(command: str, launcher: Path) -> None:
    shell = ctypes.WinDLL("shell32")
    shell.CommandLineToArgvW.argtypes = [wintypes.LPCWSTR, ctypes.POINTER(ctypes.c_int)]
    shell.CommandLineToArgvW.restype = ctypes.POINTER(wintypes.LPWSTR)
    kernel = ctypes.WinDLL("kernel32")
    kernel.LocalFree.argtypes = [ctypes.c_void_p]
    project = r"D:\项目 空格\角色.ccProject"
    count = ctypes.c_int()
    argv = shell.CommandLineToArgvW(command.replace("%1", project), ctypes.byref(count))
    assert argv
    try:
        assert [argv[i] for i in range(count.value)] == [str(launcher), project]
    finally:
        kernel.LocalFree(argv)


def main() -> None:
    assert len(sys.argv) <= 2
    assert len(sys.argv) == 1 or sys.argv[1] == "5.12.5"
    qt_host = (ROOT.parent / "_ThirdParty/Qt/5.12.5/msvc2017_64/bin"
               if len(sys.argv) == 2 else HOST)
    manifest = json.loads((ROOT / "build/inno/test-manifest.json").read_text(encoding="utf-8"))
    assert manifest["test_mode"]
    installer = Path(manifest["installer"]).resolve()
    assert installer.is_relative_to((ROOT / "build/inno/test-package").resolve())
    assert hashlib.sha256(installer.read_bytes()).hexdigest() == manifest["sha256"]
    assert value(EXT) is None and value(PROG) is None

    target = (ROOT / "build/inno/association-host").resolve()
    assert target.is_relative_to((ROOT / "build/inno").resolve())
    host_files = ("CharacterCreator.exe", "Qt5Core.dll", "Qt5Gui.dll", "Qt5Widgets.dll",
                  "Qt5Qml.dll", "Qt5Quick.dll", "Qt5QuickWidgets.dll")
    if target.exists():
        # Reuse only a fixture left by a prior interrupted test, never an
        # arbitrary directory selected by the user.
        assert {path.name for path in target.iterdir()} == set(host_files)
    else:
        target.mkdir()
        for name in host_files:
            shutil.copy2((HOST if name == "CharacterCreator.exe" else qt_host) / name,
                         target / name)
    original_hash = hashlib.sha256((target / "CharacterCreator.exe").read_bytes()).hexdigest()
    launcher = target / "ChineseLauncher/CharacterCreatorChineseLauncher.exe"
    command_key = PROG + r"\shell\open\command"

    def install(tasks: str = "fileassoc") -> None:
        subprocess.run([str(installer), "/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART",
                        "/DIR=" + str(target), "/TASKS=" + tasks], check=True)

    custom_dictionary = target / "ChineseLauncher/translations/custom_zh.json"

    def uninstall(preserve_custom: bool = False) -> None:
        subprocess.run([str(target / "ChineseLauncher/.inno/unins000.exe"),
                        "/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART"], check=True)
        for _ in range(100):
            if not launcher.exists() and (preserve_custom or not launcher.parent.exists()):
                break
            time.sleep(0.1)
        assert not launcher.exists()
        assert not (launcher.parent / "CharacterCreatorChineseHook.dll").exists()
        if preserve_custom:
            assert custom_dictionary.read_text(encoding="utf-8") == '{"custom": true}'
        else:
            assert not launcher.parent.exists()

    for case in ("absent", "previous", "later_change", "opt_out"):
        if case != "absent":
            set_value(EXT, "Existing.CharacterCreatorProject")
        set_value(EXT, "preserve unrelated value", "FixtureMarker")
        install()
        assert value(EXT) == "CharacterCreatorChinese.Project"
        check_arguments(value(command_key), launcher)
        assert value(PROG + r"\DefaultIcon") == '"' + str(target / "ChineseLauncher/charactercreator.ico") + '",0'
        install()  # Upgrade must retain the original backup.
        assert value(EXT) == "CharacterCreatorChinese.Project"
        if case == "later_change":
            set_value(EXT, "User.Selected.OtherApp")
        if case == "opt_out":
            install("")
            assert value(EXT) == "Existing.CharacterCreatorProject"
            custom_dictionary.write_text('{"custom": true}', encoding="utf-8")
        uninstall(preserve_custom=case == "opt_out")
        expected = None if case == "absent" else "Existing.CharacterCreatorProject"
        if case == "later_change":
            expected = "User.Selected.OtherApp"
        assert value(EXT) == expected, case
        assert value(EXT, "FixtureMarker") == "preserve unrelated value"
        assert value(command_key) is None
        assert hashlib.sha256((target / "CharacterCreator.exe").read_bytes()).hexdigest() == original_hash
        clear_extension()
        print("PASS:", case)

    assert value(EXT) is None and value(PROG) is None
    assert not any(path.is_symlink() for path in target.rglob("*"))
    shutil.rmtree(target)
    print("PASS: isolated association install/upgrade/restore and Unicode project path",
          qt_host)


if __name__ == "__main__":
    main()
