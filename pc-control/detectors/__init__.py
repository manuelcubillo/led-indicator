"""
detectors - Platform-specific checks for "is the microphone / webcam in use?".

Each backend exposes:
    microphone_in_use() -> bool
    camera_in_use() -> bool
"""
from __future__ import annotations

import sys
from typing import Callable

if sys.platform == "darwin":
    from .macos import camera_in_use, microphone_in_use
elif sys.platform == "win32":
    from .windows import camera_in_use, microphone_in_use
else:
    raise ImportError(f"Unsupported platform: {sys.platform} (macOS and Windows only)")


def dnd_active() -> bool:
    """Do Not Disturb. Not implemented yet."""
    return False


DETECTORS: dict[str, Callable[[], bool]] = {
    "microphone": microphone_in_use,
    "camera": camera_in_use,
    "dnd": dnd_active,
}

__all__ = ["DETECTORS", "camera_in_use", "microphone_in_use", "dnd_active"]
