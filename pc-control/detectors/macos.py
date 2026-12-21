"""
macos.py - Microphone / camera usage on macOS via CoreAudio and CoreMediaIO.

Both frameworks expose a per-device "is running somewhere" property, which is
true when ANY process on the system is capturing from that device. This is the
same signal that drives the orange/green privacy dots in the menu bar.

Uses ctypes only: no pyobjc dependency and no special permissions required
(we only query device state, we never open the devices).
"""
from __future__ import annotations

import ctypes
import struct

_CoreAudio = ctypes.CDLL("/System/Library/Frameworks/CoreAudio.framework/CoreAudio")
_CoreMediaIO = ctypes.CDLL("/System/Library/Frameworks/CoreMediaIO.framework/CoreMediaIO")


def _fourcc(code: str) -> int:
    return struct.unpack(">I", code.encode("ascii"))[0]


class _PropertyAddress(ctypes.Structure):
    """AudioObjectPropertyAddress / CMIOObjectPropertyAddress (same layout)."""
    _fields_ = [
        ("mSelector", ctypes.c_uint32),
        ("mScope", ctypes.c_uint32),
        ("mElement", ctypes.c_uint32),
    ]


_SYSTEM_OBJECT = 1                         # kAudioObjectSystemObject / kCMIOObjectSystemObject
_ELEMENT_MAIN = 0
_SCOPE_GLOBAL = _fourcc("glob")
_SCOPE_INPUT = _fourcc("inpt")
_PROP_DEVICES = _fourcc("dev#")            # k{Audio,CMIO}HardwarePropertyDevices
_PROP_STREAMS = _fourcc("stm#")            # kAudioDevicePropertyStreams
_PROP_RUNNING_SOMEWHERE = _fourcc("gone")  # k{Audio,CMIO}DevicePropertyDeviceIsRunningSomewhere

_u32 = ctypes.c_uint32
_p_addr = ctypes.POINTER(_PropertyAddress)
_p_u32 = ctypes.POINTER(_u32)

# OSStatus AudioObjectGetPropertyDataSize(id, addr, qualSize, qual, UInt32* outSize)
_CoreAudio.AudioObjectGetPropertyDataSize.argtypes = [_u32, _p_addr, _u32, ctypes.c_void_p, _p_u32]
_CoreAudio.AudioObjectGetPropertyDataSize.restype = ctypes.c_int32
# OSStatus AudioObjectGetPropertyData(id, addr, qualSize, qual, UInt32* ioSize, void* out)
_CoreAudio.AudioObjectGetPropertyData.argtypes = [_u32, _p_addr, _u32, ctypes.c_void_p, _p_u32, ctypes.c_void_p]
_CoreAudio.AudioObjectGetPropertyData.restype = ctypes.c_int32

# OSStatus CMIOObjectGetPropertyDataSize(id, addr, qualSize, qual, UInt32* outSize)
_CoreMediaIO.CMIOObjectGetPropertyDataSize.argtypes = [_u32, _p_addr, _u32, ctypes.c_void_p, _p_u32]
_CoreMediaIO.CMIOObjectGetPropertyDataSize.restype = ctypes.c_int32
# OSStatus CMIOObjectGetPropertyData(id, addr, qualSize, qual, UInt32 size, UInt32* used, void* out)
_CoreMediaIO.CMIOObjectGetPropertyData.argtypes = [_u32, _p_addr, _u32, ctypes.c_void_p, _u32, _p_u32, ctypes.c_void_p]
_CoreMediaIO.CMIOObjectGetPropertyData.restype = ctypes.c_int32


# ----------------------------------------------------------------- CoreAudio
def _audio_size(obj: int, selector: int, scope: int) -> int:
    addr = _PropertyAddress(selector, scope, _ELEMENT_MAIN)
    size = _u32(0)
    if _CoreAudio.AudioObjectGetPropertyDataSize(obj, ctypes.byref(addr), 0, None, ctypes.byref(size)):
        return 0
    return size.value


def _audio_u32_array(obj: int, selector: int, scope: int) -> list[int]:
    size = _audio_size(obj, selector, scope)
    count = size // ctypes.sizeof(_u32)
    if not count:
        return []
    buf = (_u32 * count)()
    io_size = _u32(size)
    addr = _PropertyAddress(selector, scope, _ELEMENT_MAIN)
    if _CoreAudio.AudioObjectGetPropertyData(obj, ctypes.byref(addr), 0, None, ctypes.byref(io_size), buf):
        return []
    return list(buf[: io_size.value // ctypes.sizeof(_u32)])


def microphone_in_use() -> bool:
    """True if any audio input device is being captured by some process."""
    for dev in _audio_u32_array(_SYSTEM_OBJECT, _PROP_DEVICES, _SCOPE_GLOBAL):
        if _audio_size(dev, _PROP_STREAMS, _SCOPE_INPUT) == 0:
            continue  # Output-only device (speakers, HDMI...).
        running = _audio_u32_array(dev, _PROP_RUNNING_SOMEWHERE, _SCOPE_GLOBAL)
        if running and running[0]:
            return True
    return False


# --------------------------------------------------------------- CoreMediaIO
def _cmio_u32_array(obj: int, selector: int) -> list[int]:
    addr = _PropertyAddress(selector, _SCOPE_GLOBAL, _ELEMENT_MAIN)
    size = _u32(0)
    if _CoreMediaIO.CMIOObjectGetPropertyDataSize(obj, ctypes.byref(addr), 0, None, ctypes.byref(size)):
        return []
    count = size.value // ctypes.sizeof(_u32)
    if not count:
        return []
    buf = (_u32 * count)()
    used = _u32(0)
    if _CoreMediaIO.CMIOObjectGetPropertyData(
        obj, ctypes.byref(addr), 0, None, size.value, ctypes.byref(used), buf
    ):
        return []
    return list(buf[: used.value // ctypes.sizeof(_u32)])


def camera_in_use() -> bool:
    """True if any video capture device (built-in or USB webcam) is streaming."""
    for dev in _cmio_u32_array(_SYSTEM_OBJECT, _PROP_DEVICES):
        running = _cmio_u32_array(dev, _PROP_RUNNING_SOMEWHERE)
        if running and running[0]:
            return True
    return False
