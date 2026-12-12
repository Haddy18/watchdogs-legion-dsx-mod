"""Small client for the DSX local UDP API.

DSX listens on 127.0.0.1:6969 (Settings > Networking > Mod system).  A packet
is JSON: {"instructions": [{"type": 1, "parameters": [0, 2, 22, 2, 6, 6]}]}.
The first parameter of every instruction is the controller index.

Instruction types used here:
  1   TriggerUpdate   side (1 left, 2 right), mode, mode values
  7   ResetToUserSettings
  9   Rumble          large motor 0-255, small motor 0-255, duration ms
  10  Haptics         form 0 stop, form 1 preset
"""

import json
import socket
import time

# Trigger modes (DSX v3 numbers).
OFF = 20
FEEDBACK = 21
WEAPON = 22
VIBRATION = 23
SLOPE_FEEDBACK = 24
MULTIPLE_POSITION_FEEDBACK = 25
MULTIPLE_POSITION_VIBRATION = 26

# Legacy modes kept for the softer presets.
GALLOPING = 15
RESISTANCE = 13
AUTOMATIC_GUN = 17
SEMI_AUTOMATIC_GUN = 16

SIDE_LEFT = 1
SIDE_RIGHT = 2

# Haptics waveforms.
SINE = 0
SQUARE = 1
TRIANGLE = 2
SAWTOOTH = 3
WHITE_NOISE = 4
PINK_NOISE = 5

DEFAULT_PORT = 6969


class DSX:
    def __init__(self, port=DEFAULT_PORT, timeout=0.35):
        self.address = ("127.0.0.1", port)
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.settimeout(timeout)
        self.last_trigger = {}          # (index, side) -> (mode, values)
        self.last_haptic = None         # (index, form, payload)
        self._haptic_time = 0.0
        self._rumble_time = 0.0

    # --- low level -------------------------------------------------------
    def send(self, instructions):
        if not instructions:
            return None
        packet = json.dumps({"instructions": instructions}).encode("utf-8")
        try:
            self.sock.sendto(packet, self.address)
        except OSError:
            return None
        return self._reply()

    def _reply(self):
        try:
            data, _ = self.sock.recvfrom(8192)
        except OSError:
            return None
        try:
            return json.loads(data.decode("utf-8", "replace"))
        except ValueError:
            return {"Status": data.decode("utf-8", "replace")}

    def status(self):
        return self.send([{"type": 0, "parameters": [0]}])

    def connected(self):
        reply = self.status()
        return bool(reply and reply.get("isControllerConnected"))

    # --- triggers --------------------------------------------------------
    def trigger(self, side, mode, values=(), index=0, force=False):
        values = list(values)
        key = (index, side)
        if not force and self.last_trigger.get(key) == (mode, tuple(values)):
            return None
        self.last_trigger[key] = (mode, tuple(values))
        return self.send([{"type": 1, "parameters": [index, side, mode] + values}])

    def reset_triggers(self, index=0):
        self.last_trigger.clear()
        return self.send([
            {"type": 1, "parameters": [index, SIDE_LEFT, OFF]},
            {"type": 1, "parameters": [index, SIDE_RIGHT, OFF]},
        ])

    def reset(self, index=0):
        self.last_trigger.clear()
        self.last_haptic = None
        return self.send([{"type": 7, "parameters": [index]}])

    # --- haptics ---------------------------------------------------------
    def haptic(self, waveform, frequency, intensity, duration, index=0):
        """One haptic pulse.  DSX accepts one change per 20 ms."""
        now = time.monotonic()
        if now - self._haptic_time < 0.02:
            return None
        self._haptic_time = now
        payload = (SINE, waveform, int(frequency), int(intensity), int(duration))
        self.last_haptic = payload
        return self.send([{"type": 10, "parameters": [index, 1] + list(payload[1:])}])

    def stop_haptics(self, index=0):
        self.last_haptic = None
        return self.send([{"type": 10, "parameters": [index, 0]}])

    def rumble(self, large, small, duration=120, index=0):
        now = time.monotonic()
        if now - self._rumble_time < 0.02:
            return None
        self._rumble_time = now
        return self.send([{
            "type": 9,
            "parameters": [index, max(0, min(255, int(large))),
                           max(0, min(255, int(small))), int(duration)],
        }])
