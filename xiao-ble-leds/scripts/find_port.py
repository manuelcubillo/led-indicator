"""
PlatformIO pre-script: pick the XIAO's USB port automatically.

macOS names the native USB-CDC port /dev/cu.usbmodem<N>, and <N> changes
with the USB socket / reconnects. PlatformIO's own auto-detection may pick
a Bluetooth serial port instead (headphones...), and this platform does not
expand wildcards in upload_port. So: if no port was given explicitly
(--upload-port or upload_port in platformio.ini), use the first usbmodem.
"""
import glob

Import("env")  # noqa: F821  (injected by PlatformIO/SCons)

if not env.subst("$UPLOAD_PORT"):  # noqa: F821
    ports = sorted(glob.glob("/dev/cu.usbmodem*")) + sorted(glob.glob("/dev/ttyACM*"))
    if ports:
        env.Replace(UPLOAD_PORT=ports[0])  # noqa: F821
        print(f"find_port.py: using {ports[0]}")
    else:
        print("find_port.py: no /dev/cu.usbmodem* found. Reconnect the board or "
              "enter download mode (hold BOOT, tap RESET, release BOOT).")
