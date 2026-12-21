"""
xiao_leds.py - Reusable async client for the XIAO ESP32-C6 BLE LED firmware.

Wraps bleak so other scripts can do:

    async with XiaoLedClient() as dev:
        await dev.send("red on")

The device speaks a small text protocol (see README.md / command_parser.h).
"""
from __future__ import annotations

import asyncio
import time
from datetime import datetime
from typing import Callable, Optional

from bleak import BleakClient, BleakScanner
from bleak.backends.device import BLEDevice

# --- GATT identifiers (must match include/config.h) -------------------------
DEVICE_NAME = "led_indicator"
LED_SERVICE_UUID = "e3043156-aada-4147-8a92-5e029e581e06"
CMD_CHAR_UUID = "512dae39-4b3a-41d4-8493-01088e664d61"
STATUS_CHAR_UUID = "a381fdeb-f8a0-47a2-a166-ad0fc7311a78"
BATTERY_LEVEL_UUID = "00002a19-0000-1000-8000-00805f9b34fb"

StatusHandler = Callable[[str], None]
BatteryHandler = Callable[[int], None]

# Status lines announcing that the board is about to drop the link on purpose.
# The value is the message printed when the disconnection then happens.
EXPECTED_DISCONNECT_PREFIXES = {
    "OFF": "Device powered off with its button (press it again to wake it up)",
    "SLEEP": "Device entered its scheduled deep sleep",
}


def expected_disconnect_reason(line: str) -> Optional[str]:
    """Return a description if `line` announces a planned disconnection."""
    word = line.split(" ", 1)[0]
    return EXPECTED_DISCONNECT_PREFIXES.get(word)


def local_utc_offset_minutes() -> int:
    """Current offset of the PC's local time from UTC, DST included."""
    offset = datetime.now().astimezone().utcoffset()
    return int(offset.total_seconds() // 60) if offset else 0


class XiaoLedClient:
    """Async BLE client. Use as an async context manager."""

    def __init__(
        self,
        address: Optional[str] = None,
        on_status: Optional[StatusHandler] = None,
        on_battery: Optional[BatteryHandler] = None,
        scan_timeout: float = 10.0,
    ) -> None:
        self._address = address
        self._on_status = on_status or (lambda line: print(f"< {line}"))
        self._on_battery = on_battery or (lambda pct: print(f"< battery {pct}%"))
        self._scan_timeout = scan_timeout
        self._client: Optional[BleakClient] = None
        # Set when the board announces it is going to sleep / power off.
        self._expected_disconnect: Optional[str] = None

    # ------------------------------------------------------------------ setup
    async def _find_device(self) -> BLEDevice | str:
        """Return the explicit address, or scan for the LED service UUID."""
        if self._address:
            return self._address

        def match(dev: BLEDevice, adv) -> bool:
            uuids = [u.lower() for u in (adv.service_uuids or [])]
            return LED_SERVICE_UUID in uuids or (adv.local_name == DEVICE_NAME)

        device = await BleakScanner.find_device_by_filter(match, timeout=self._scan_timeout)
        if device is None:
            raise RuntimeError(
                f"'{DEVICE_NAME}' not found. Is it powered, advertising and not asleep?"
            )
        return device

    async def connect(self) -> None:
        target = await self._find_device()
        self._expected_disconnect = None
        self._client = BleakClient(target, disconnected_callback=self._handle_disconnect)
        await self._client.connect()

        await self._client.start_notify(STATUS_CHAR_UUID, self._handle_status)
        await self._client.start_notify(BATTERY_LEVEL_UUID, self._handle_battery)

        # The board has no RTC battery: always push the PC clock on connect.
        await self.sync_time()

    async def disconnect(self) -> None:
        if self._client and self._client.is_connected:
            await self._client.disconnect()

    async def __aenter__(self) -> "XiaoLedClient":
        await self.connect()
        return self

    async def __aexit__(self, *exc) -> None:
        await self.disconnect()

    # --------------------------------------------------------------- commands
    @property
    def is_connected(self) -> bool:
        return bool(self._client and self._client.is_connected)

    async def send(self, command: str) -> None:
        """Write one text command (e.g. 'blue blink 500')."""
        if not self.is_connected:
            raise RuntimeError("Not connected")
        await self._client.write_gatt_char(CMD_CHAR_UUID, command.strip().encode(), response=True)

    async def sync_time(self) -> None:
        await self.send(f"time {int(time.time())} {local_utc_offset_minutes()}")

    async def read_battery(self) -> int:
        data = await self._client.read_gatt_char(BATTERY_LEVEL_UUID)
        return data[0]

    # -------------------------------------------------------------- callbacks
    def _handle_status(self, _char, data: bytearray) -> None:
        line = data.decode(errors="replace")
        reason = expected_disconnect_reason(line)
        if reason:
            self._expected_disconnect = reason
        self._on_status(line)

    def _handle_battery(self, _char, data: bytearray) -> None:
        if data:
            self._on_battery(data[0])

    def _handle_disconnect(self, _client: BleakClient) -> None:
        if self._expected_disconnect:
            print(f"* {self._expected_disconnect}")
        else:
            print("! Disconnected from device")


async def _demo() -> None:
    """Quick smoke test: cycle through the three LEDs."""
    async with XiaoLedClient() as dev:
        for color in ("red", "yellow", "blue"):
            await dev.send(f"{color} on")
            await asyncio.sleep(0.5)
        await dev.send("all off")
        await asyncio.sleep(0.5)


if __name__ == "__main__":
    asyncio.run(_demo())
