"""Watch Dogs: Legion — DSX mod.

Detects the game, reads the controller and sends adaptive trigger effects and
haptics to DSX over its local UDP API.

    python mod.py                 # run it next to the game
    python mod.py --debug         # print what is sent
    python mod.py --no-game-check # work even before the game starts
"""

import argparse
import ctypes
import sys
import time

from ctypes import wintypes as w

import dsx
import effects
import pad

GAME_EXE = "watchdogslegion.exe"

TH32CS_SNAPPROCESS = 0x00000002
MAX_PATH = 260


class PROCESSENTRY32W(ctypes.Structure):
    _fields_ = [
        ("dwSize", w.DWORD),
        ("cntUsage", w.DWORD),
        ("th32ProcessID", w.DWORD),
        ("th32DefaultHeapID", ctypes.POINTER(ctypes.c_ulong)),
        ("th32ModuleID", w.DWORD),
        ("cntThreads", w.DWORD),
        ("th32ParentProcessID", w.DWORD),
        ("pcPriClassBase", ctypes.c_long),
        ("dwFlags", w.DWORD),
        ("szExeFile", w.WCHAR * MAX_PATH),
    ]


kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
kernel32.CreateToolhelp32Snapshot.restype = ctypes.c_void_p
kernel32.CreateToolhelp32Snapshot.argtypes = [w.DWORD, w.DWORD]
kernel32.Process32FirstW.argtypes = [ctypes.c_void_p, ctypes.POINTER(PROCESSENTRY32W)]
kernel32.Process32NextW.argtypes = [ctypes.c_void_p, ctypes.POINTER(PROCESSENTRY32W)]
kernel32.CloseHandle.argtypes = [ctypes.c_void_p]

user32 = ctypes.WinDLL("user32", use_last_error=True)

VK_CONTROL = 0x11
VK_MENU = 0x12
VK_V = 0x56
VK_F8 = 0x77


def game_running(exe=GAME_EXE):
    snapshot = kernel32.CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
    if not snapshot or snapshot == ctypes.c_void_p(-1).value:
        return False
    entry = PROCESSENTRY32W()
    entry.dwSize = ctypes.sizeof(entry)
    try:
        ok = kernel32.Process32FirstW(ctypes.c_void_p(snapshot), ctypes.byref(entry))
        while ok:
            if entry.szExeFile.lower() == exe:
                return True
            ok = kernel32.Process32NextW(ctypes.c_void_p(snapshot), ctypes.byref(entry))
    finally:
        kernel32.CloseHandle(ctypes.c_void_p(snapshot))
    return False


def _down(vk):
    return bool(user32.GetAsyncKeyState(vk) & 0x8000)


class Hotkeys:
    """Ctrl+Alt+V toggles vehicle mode, F8 exits."""

    def __init__(self):
        self._vehicle_down = False

    def poll(self):
        toggle = _down(VK_CONTROL) and _down(VK_MENU) and _down(VK_V)
        pressed = toggle and not self._vehicle_down
        self._vehicle_down = toggle
        return pressed, _down(VK_F8)


class Mod:
    def __init__(self, debug=False, check_game=True):
        self.client = dsx.DSX()
        self.effects = effects.Effects(self.client)
        self.reader = pad.PadReader().start()
        self.hotkeys = Hotkeys()
        self.debug = debug
        self.check_game = check_game
        self.active = False
        self._prev_buttons = set()
        self._last_game_check = 0.0
        self._running = False

    def log(self, *args):
        if self.debug:
            print(*args, flush=True)

    def _enter(self):
        self.log("effects on")
        self.active = True
        self.effects.clear()

    def _leave(self):
        self.log("effects off")
        self.active = False
        self.effects.clear()

    def step(self, now):
        if now - self._last_game_check > 1.0:
            self._running = game_running()
            self._last_game_check = now
        running = self._running or not self.check_game
        if running and not self.active:
            self._enter()
        elif not running and self.active:
            self._leave()

        if not self.active:
            return
        if not self.reader.alive():
            self.reader.scan()

        state = self.reader.snapshot()
        added = state.buttons - self._prev_buttons
        self._prev_buttons = set(state.buttons)
        if added:
            self.log("buttons", sorted(added))
            self.effects.edge_buttons(added)
        self.effects.update(state, now)

    def run(self):
        last = time.monotonic()
        try:
            while True:
                now = time.monotonic()
                toggle, quit_now = self.hotkeys.poll()
                if toggle:
                    self.effects.set_vehicle(not self.effects.vehicle)
                    self.log("vehicle mode:", self.effects.vehicle)
                if quit_now:
                    break
                self.step(now)
                last = now
                time.sleep(0.02)
        except KeyboardInterrupt:
            pass
        finally:
            self.reader.stop()
            self.effects.clear()
            self.client.reset()


def main():
    parser = argparse.ArgumentParser(description="Watch Dogs: Legion DSX mod")
    parser.add_argument("--debug", action="store_true", help="print every effect")
    parser.add_argument("--no-game-check", action="store_true",
                        help="keep the effects on without the game")
    args = parser.parse_args()

    if not dsx.DSX().connected():
        print("DSX is not answering on 127.0.0.1:6969.")
        print("Check DSX > Settings > Networking > Mod system.")
        return 1

    Mod(debug=args.debug, check_game=not args.no_game_check).run()
    return 0


if __name__ == "__main__":
    sys.exit(main())
