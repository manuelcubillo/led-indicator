"""
windows.py - Microphone / camera usage on Windows 10/11.

Windows records every app that accesses the mic or webcam under
HKCU\\...\\CapabilityAccessManager\\ConsentStore\\<capability>. While an app is
using the device its LastUsedTimeStop value is 0. This is what powers the
"in use" indicators in Settings > Privacy.
"""
from __future__ import annotations

import winreg

_CONSENT_STORE = r"Software\Microsoft\Windows\CurrentVersion\CapabilityAccessManager\ConsentStore"


def _any_in_use(key) -> bool:
    try:
        start, _ = winreg.QueryValueEx(key, "LastUsedTimeStart")
        stop, _ = winreg.QueryValueEx(key, "LastUsedTimeStop")
        if start and stop == 0:
            return True
    except FileNotFoundError:
        pass

    i = 0
    while True:
        try:
            name = winreg.EnumKey(key, i)
        except OSError:
            return False
        with winreg.OpenKey(key, name) as sub:
            if _any_in_use(sub):  # Recurses into NonPackaged\<exe path> too.
                return True
        i += 1


def _capability_in_use(capability: str) -> bool:
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, rf"{_CONSENT_STORE}\{capability}") as key:
            return _any_in_use(key)
    except FileNotFoundError:
        return False


def microphone_in_use() -> bool:
    return _capability_in_use("microphone")


def camera_in_use() -> bool:
    return _capability_in_use("webcam")
