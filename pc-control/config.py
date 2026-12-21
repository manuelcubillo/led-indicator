"""
config.py - Which PC states are reported to the led_indicator board.

The PC only tells the board WHAT is in use ("mic on", "cam off"...). What
the board shows for each signal (LED, steady/blink, brightness, duration)
is configured on the board itself, from its web page or with the "cfg"
command (see xiao-ble-leds/README.md, section 4).
"""
from __future__ import annotations

from dataclasses import dataclass


@dataclass(frozen=True)
class Signal:
    board_name: str          # Name in the firmware protocol: "<board_name> on|off".
    enabled: bool = True     # Disabled signals are neither detected nor sent.

    @property
    def on_command(self) -> str:
        return f"{self.board_name} on"

    @property
    def off_command(self) -> str:
        return f"{self.board_name} off"


SIGNALS: dict[str, Signal] = {
    "microphone": Signal("mic"),
    "camera": Signal("cam"),
    # Do Not Disturb: reserved, the detector is not implemented yet.
    "dnd": Signal("dnd", enabled=False),
}

# While a signal is active its "on" is re-sent this often (seconds), so a board
# that rebooted catches up. Keep it well below the board's signal timeout
# (120 s by default, configurable on its web page), or the board will treat
# the signal as gone between two refreshes.
RESEND_INTERVAL = 30.0

# How often the PC state is sampled (seconds). Changes (ON -> OFF included)
# are sent right away, so the board reacts within this delay.
POLL_INTERVAL = 2.0

# Wait between reconnection attempts when the board is not reachable
# (powered off, out of range or in its deep-sleep window).
RECONNECT_INTERVAL = 30.0
