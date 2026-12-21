"""
send_test.py - End-to-end check of the BLE link with the led_indicator board.

1. Scans and lists every BLE device that looks like the board (name/RSSI).
2. Connects, subscribes to STATUS notifications and syncs the clock.
3. Sends a fixed sequence of commands (one of them invalid on purpose) and
   prints each reply, so it can be compared with the board's serial log
   (`pio device monitor`) and the web monitor page.

Usage:
    python send_test.py                 # default sequence
    python send_test.py "red on" ...    # your own commands
"""
from __future__ import annotations

import asyncio
import sys
import time

from bleak import BleakScanner

from xiao_leds import DEVICE_NAME, LED_SERVICE_UUID, XiaoLedClient

DEFAULT_SEQUENCE = [
    "status",
    "red on",
    "yellow blink 400",
    "blue bright 30",
    "blue on",
    "purple on",          # invalid on purpose -> "ERR unknown command"
    "all blink 1000",
    "all off",
]

T0 = time.monotonic()


def stamp() -> str:
    return f"[{time.monotonic() - T0:6.2f}s]"


async def scan() -> None:
    print(f"{stamp()} Scanning 5 s for '{DEVICE_NAME}'...")
    found = await BleakScanner.discover(timeout=5.0, return_adv=True)
    hits = [
        (dev, adv) for dev, adv in found.values()
        if adv.local_name == DEVICE_NAME or LED_SERVICE_UUID in [u.lower() for u in adv.service_uuids]
    ]
    if not hits:
        print(f"{stamp()} Not visible. Is it powered and advertising?")
        return
    for dev, adv in hits:
        print(f"{stamp()} Visible: name={adv.local_name!r} address={dev.address} RSSI={adv.rssi} dBm")


async def main() -> int:
    commands = sys.argv[1:] or DEFAULT_SEQUENCE
    await scan()

    def on_status(line: str) -> None:
        print(f"{stamp()}   < {line}")

    def on_battery(pct: int) -> None:
        print(f"{stamp()}   < battery {pct}%")

    print(f"{stamp()} Connecting...")
    async with XiaoLedClient(on_status=on_status, on_battery=on_battery) as dev:
        print(f"{stamp()} Connected (clock synced).")
        for cmd in commands:
            print(f"{stamp()} > {cmd}")
            await dev.send(cmd)
            await asyncio.sleep(1.0)   # Time to see the LED and the replies.
    print(f"{stamp()} Disconnected. Done.")
    return 0


if __name__ == "__main__":
    sys.exit(asyncio.run(main()))
