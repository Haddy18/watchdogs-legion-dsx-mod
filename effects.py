"""Turn controller input into adaptive trigger effects and haptics.

Everything lives in the constants below, so tuning is a matter of numbers.
The mod never reads game memory: it reacts to what the player does.
"""

import dsx

# --- adaptive triggers ---------------------------------------------------
# (mode, values) sent to DSX.  Start/end positions and strengths are 0-9 / 1-8.

TRIGGER_L_IDLE = (dsx.FEEDBACK, (2, 3))            # light wall, feels the aim press
TRIGGER_L_AIM = (dsx.SLOPE_FEEDBACK, (1, 9, 2, 7))  # grows while aiming
TRIGGER_L_VEHICLE = (dsx.FEEDBACK, (6, 5))          # brake pedal, hard at the end

TRIGGER_R_IDLE = (dsx.WEAPON, (2, 6, 6))            # trigger break of a gun
TRIGGER_R_AIM = (dsx.WEAPON, (1, 5, 9))             # heavier break while aiming
TRIGGER_R_FIRE = (dsx.VIBRATION, (1, 6, 14))        # buzz while firing
TRIGGER_R_VEHICLE = (dsx.SLOPE_FEEDBACK, (1, 9, 1, 6))  # throttle pedal

# --- haptics -------------------------------------------------------------
SHOT = (dsx.WHITE_NOISE, 120, 120, 60)
SHOT_AUTO = (dsx.WHITE_NOISE, 140, 95, 35)
WEAPON_SWITCH = (dsx.SINE, 180, 45, 30)
AIM_IN = (dsx.SINE, 220, 30, 25)
AIM_OUT = (dsx.SINE, 140, 18, 20)
VEHICLE_ON = (dsx.SINE, 90, 60, 120)
VEHICLE_OFF = (dsx.SINE, 60, 40, 100)

# --- lights --------------------------------------------------------------
COLOR_IDLE = (0, 60, 140)
COLOR_AIM = (200, 200, 200)
COLOR_FIRE = (200, 40, 30)
COLOR_VEHICLE = (200, 90, 0)

THRESHOLD = 30          # 0-255, when a trigger counts as pressed
ACTIVE = 6              # 0-255, when the trigger starts to move
HOLD = 0.35             # seconds the effect stays after you let go
AUTO_REPEAT = 0.09      # seconds between shots while R2 stays down
LIGHT_DIM = 120         # 0-255 brightness
ALWAYS_ON = False       # True: keep both triggers loaded all the time


class Effects:
    def __init__(self, client):
        self.client = client
        self.vehicle = False
        self._aiming = False
        self._firing = False
        self._last_shot = 0.0
        self._color = None
        self._applied = (None, None)
        self._left_until = 0.0
        self._right_until = 0.0
        self._idle = True

    # --- public ----------------------------------------------------------
    def update(self, state, now):
        aim = state.l2 > THRESHOLD
        fire = state.r2 > THRESHOLD

        if aim and not self._aiming:
            self.client.haptic(*AIM_IN)
        elif not aim and self._aiming:
            self.client.haptic(*AIM_OUT)

        if fire and not self._firing:
            self.client.haptic(*(SHOT if not self.vehicle else VEHICLE_ON))
            self._last_shot = now
        elif fire and self._firing and not self.vehicle and now - self._last_shot > AUTO_REPEAT:
            self.client.haptic(*SHOT_AUTO)
            self._last_shot = now

        if not fire and self._firing and self.vehicle:
            self.client.haptic(*VEHICLE_OFF)

        if "l1" in state.buttons or "r1" in state.buttons:
            pass  # weapon switch is handled from the edge below
        self._aiming, self._firing = aim, fire
        self._apply_triggers(state, aim, fire, now)
        self._apply_light(aim, fire)

    def edge_buttons(self, added):
        if "l1" in added:
            self.client.haptic(*WEAPON_SWITCH)

    def set_vehicle(self, value):
        self.vehicle = value
        self._applied = (None, None)
        self.client.haptic(*(VEHICLE_ON if value else VEHICLE_OFF))

    def clear(self):
        self.client.reset()
        self._applied = (None, None)
        self._color = None
        self._idle = True

    # --- internals -------------------------------------------------------
    def _apply_triggers(self, state, aim, fire, now):
        if state.l2 > ACTIVE:
            self._left_until = now + HOLD
        if state.r2 > ACTIVE:
            self._right_until = now + HOLD

        if self.vehicle:
            left = TRIGGER_L_VEHICLE
            right = TRIGGER_R_VEHICLE
        else:
            left = TRIGGER_L_AIM if aim else TRIGGER_L_IDLE
            if fire:
                right = TRIGGER_R_FIRE
            elif aim:
                right = TRIGGER_R_AIM
            else:
                right = TRIGGER_R_IDLE

        if not ALWAYS_ON:
            if now > self._left_until:
                left = (dsx.OFF, ())
            if now > self._right_until:
                right = (dsx.OFF, ())
            idle = left[0] == dsx.OFF and right[0] == dsx.OFF
            if idle:
                if not self._idle:
                    # Hand the controller back: no leftover effect in menus.
                    self.client.reset()
                    self._applied = (None, None)
                    self._color = None
                    self._idle = True
                return
            self._idle = False

        if left != self._applied[0]:
            self.client.trigger(dsx.SIDE_LEFT, left[0], left[1])
            self._applied = (left, self._applied[1])
        if right != self._applied[1]:
            self.client.trigger(dsx.SIDE_RIGHT, right[0], right[1])
            self._applied = (self._applied[0], right)

    def _apply_light(self, aim, fire):
        if self._idle:
            return
        if self.vehicle:
            color = COLOR_VEHICLE
        elif fire:
            color = COLOR_FIRE
        elif aim:
            color = COLOR_AIM
        else:
            color = COLOR_IDLE
        if color != self._color:
            self._color = color
            self.client.send([{"type": 2, "parameters": [0, color[0], color[1], color[2], LIGHT_DIM]}])
