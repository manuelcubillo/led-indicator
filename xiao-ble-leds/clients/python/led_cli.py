#!/usr/bin/env python3
"""
led_cli.py - Command line front-end for the XIAO ESP32-C6 BLE LEDs.

Usage:
    python led_cli.py                         # interactive shell
    python led_cli.py "red on" "blue blink 300"   # one-shot commands, then exit
    python led_cli.py --address AA:BB:CC:DD:EE:FF  # skip scanning

Interactive commands are sent verbatim to the device, plus:
    help   show the protocol
    quit   disconnect and exit
"""
from __future__ import annotations

import argparse
import asyncio
import sys

from xiao_leds import XiaoLedClient

HELP_TEXT = """\
LEDs  (target = red | yellow | blue | all)
  <target> on | off
  <target> blink [period_ms]      e.g. blue blink 400
  <target> bright <0-100>         e.g. red bright 30
Sleep window (local time, the clock is synced automatically on connect)
  sleep <start_h> <end_h>         e.g. sleep 23 7
  sleep off
Other
  status | help | quit
"""


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(description="Control the XIAO ESP32-C6 LEDs over BLE")
    p.add_argument("commands", nargs="*", help="commands to send, then exit")
    p.add_argument("--address", help="BLE address (or macOS UUID) to connect directly")
    p.add_argument("--timeout", type=float, default=10.0, help="scan timeout in seconds")
    return p.parse_args()


async def run_one_shot(dev: XiaoLedClient, commands: list[str]) -> None:
    for cmd in commands:
        print(f"> {cmd}")
        await dev.send(cmd)
        await asyncio.sleep(0.2)  # Leave time for the status notification.


async def run_interactive(dev: XiaoLedClient) -> None:
    print("Connected. Type 'help' for commands, 'quit' to exit.")
    await dev.send("status")
    loop = asyncio.get_running_loop()

    while dev.is_connected:
        # input() blocks, so run it in a thread to keep notifications flowing.
        line = (await loop.run_in_executor(None, input, "> ")).strip()
        if not line:
            continue
        if line.lower() in ("quit", "exit"):
            break
        if line.lower() == "help":
            print(HELP_TEXT)
            continue
        await dev.send(line)
        await asyncio.sleep(0.1)


async def main() -> int:
    args = parse_args()
    print("Scanning..." if not args.address else f"Connecting to {args.address}...")
    try:
        async with XiaoLedClient(address=args.address, scan_timeout=args.timeout) as dev:
            if args.commands:
                await run_one_shot(dev, args.commands)
            else:
                await run_interactive(dev)
    except (RuntimeError, OSError) as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 1
    except (KeyboardInterrupt, EOFError):
        pass
    return 0


if __name__ == "__main__":
    sys.exit(asyncio.run(main()))
