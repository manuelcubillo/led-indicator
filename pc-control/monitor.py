#!/usr/bin/env python3
"""
monitor.py - Tell the led_indicator board what is in use on this PC.

The monitor only reports state ("mic on", "cam off", "dnd on"...); the board
decides what to show for each signal (configured on its web page).

Every POLL_INTERVAL seconds the PC state is sampled. For each enabled signal:
  * OFF -> ON  -> "<signal> on" is sent at once, then again every RESEND_INTERVAL s
                  (the board drops a signal that is not refreshed in time)
  * ON  -> OFF -> "<signal> off" is sent at once, so the board switches it off
  * after every (re)connection the current state of every signal is sent,
    since the board may have been reset

The BLE connection is kept open and re-established automatically if the board
goes away (out of range, powered off or in its deep-sleep window).

Usage:
    python monitor.py
    python monitor.py --address AA:BB:CC:DD:EE:FF   # skip scanning
    python monitor.py --dry-run                     # detection only, no BLE
"""
from __future__ import annotations

import argparse
import asyncio
import logging
import signal as os_signal
import sys
import time

import config
from detectors import DETECTORS
from xiao_leds import XiaoLedClient

log = logging.getLogger("pc-control")


class LedLink:
    """Owns the BLE connection and reconnects lazily."""

    def __init__(self, address: str | None, scan_timeout: float) -> None:
        self._address = address
        self._scan_timeout = scan_timeout
        self._client: XiaoLedClient | None = None
        self._next_attempt = 0.0
        self.generation = 0  # Bumped on every new connection.

    @property
    def connected(self) -> bool:
        return bool(self._client and self._client.is_connected)

    async def ensure_connected(self) -> bool:
        if self.connected:
            return True
        if time.monotonic() < self._next_attempt:
            return False
        self._next_attempt = time.monotonic() + config.RECONNECT_INTERVAL

        await self.close()
        client = XiaoLedClient(
            address=self._address,
            scan_timeout=self._scan_timeout,
            on_status=lambda line: log.debug("< %s", line),
            on_battery=lambda pct: log.debug("< battery %d%%", pct),
        )
        log.info("Connecting to the board...")
        try:
            await client.connect()
        except Exception as exc:  # bleak raises a variety of backend errors.
            log.warning("Connection failed (%s). Retrying in %.0f s", exc, config.RECONNECT_INTERVAL)
            return False
        self._client = client
        self.generation += 1
        log.info("Connected (clock synced)")
        return True

    async def send(self, command: str) -> bool:
        if not self.connected:
            return False
        try:
            await self._client.send(command)
        except Exception as exc:
            log.warning("Send '%s' failed: %s", command, exc)
            return False
        log.info("> %s", command)
        return True

    async def close(self) -> None:
        if self._client:
            try:
                await self._client.disconnect()
            except Exception:
                pass
            self._client = None


class SignalState:
    def __init__(self, name: str, signal: config.Signal) -> None:
        self.name = name
        self.signal = signal
        self.active: bool | None = None
        self.reported: bool | None = None  # Last state the board acknowledged (None = unknown).
        self.last_on_sent = 0.0            # monotonic time of the last on_command

    def detect(self) -> bool:
        try:
            return DETECTORS[self.name]()
        except Exception as exc:
            log.error("Detector '%s' failed: %s", self.name, exc)
            return False

    def pending_command(self, now: float) -> str | None:
        if self.active != self.reported:
            return self.signal.on_command if self.active else self.signal.off_command
        if self.active and now - self.last_on_sent >= config.RESEND_INTERVAL:
            return self.signal.on_command  # Periodic refresh.
        return None

    def mark_sent(self, now: float) -> None:
        self.reported = self.active
        if self.active:
            self.last_on_sent = now


async def run(link: LedLink | None) -> None:
    states = [SignalState(n, s) for n, s in config.SIGNALS.items() if s.enabled]
    log.info("Watching: %s", ", ".join(s.name for s in states))
    generation = -1

    while True:
        now = time.monotonic()
        for st in states:
            active = st.detect()
            if active != st.active:
                log.info("%s: %s", st.name, "IN USE" if active else "idle")
                st.active = active

        if link and await link.ensure_connected():
            if link.generation != generation:
                generation = link.generation
                for st in states:
                    st.reported = None  # Board may have rebooted: resend everything.
            for st in states:
                cmd = st.pending_command(now)
                if cmd and await link.send(cmd):  # On failure it is retried next poll.
                    st.mark_sent(now)

        await asyncio.sleep(config.POLL_INTERVAL)


async def shutdown(link: LedLink) -> None:
    """Report every signal as off when the monitor stops, so the board clears them."""
    if link.connected:
        for sig in config.SIGNALS.values():
            if sig.enabled:
                await link.send(sig.off_command)
    await link.close()


def stop_on_signals() -> None:
    """Make SIGINT and SIGTERM cancel the main task, so shutdown() still runs.

    SIGINT is installed explicitly because a process started in the background
    from a non-interactive shell inherits it as ignored.
    """
    loop = asyncio.get_running_loop()
    task = asyncio.current_task()
    for sig in (os_signal.SIGINT, os_signal.SIGTERM):
        try:
            loop.add_signal_handler(sig, task.cancel)
        except (NotImplementedError, RuntimeError):  # Windows: Ctrl+C still works.
            pass


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(description="Show mic/webcam usage on the led_indicator board")
    p.add_argument("--address", help="BLE address (or macOS UUID) to connect directly")
    p.add_argument("--timeout", type=float, default=10.0, help="scan timeout in seconds")
    p.add_argument("--dry-run", action="store_true", help="only print detections, no BLE")
    p.add_argument("-v", "--verbose", action="store_true", help="also log board replies")
    return p.parse_args()


async def main() -> int:
    args = parse_args()
    logging.basicConfig(
        level=logging.DEBUG if args.verbose else logging.INFO,
        format="%(asctime)s %(levelname)-7s %(message)s",
        datefmt="%H:%M:%S",
    )
    logging.getLogger("bleak").setLevel(logging.WARNING)

    stop_on_signals()
    link = None if args.dry_run else LedLink(args.address, args.timeout)
    try:
        await run(link)
    except asyncio.CancelledError:
        asyncio.current_task().uncancel()  # Let shutdown() await normally.
        log.info("Stopping...")
    finally:
        if link:
            await shutdown(link)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(asyncio.run(main()))
    except (KeyboardInterrupt, asyncio.CancelledError):
        pass
