# Watch Dogs: Legion — DSX mod

![Watch Dogs: Legion](docs/cover.jpg)

Adaptive triggers and haptics for **Watch Dogs: Legion** on PC, through
[DSX](https://store.steampowered.com/app/1812620/DSX/).

The mod runs inside the game as `dinput8.dll`. A small second program,
`dsxhelper.exe`, sends the packets to DSX. No TrueControllerFix and no direct
HID access.

> **Store support:** only the **Ubisoft Connect** version (build 1.5.6) is
> implemented. The **Steam** version is not supported yet; see
> [#1](https://github.com/Haddy18/watchdogs-legion-dsx-mod/issues/1).

## What you feel

| Action | Left trigger (L2) | Right trigger (R2) | Haptics |
|---|---|---|---|
| Idle | no effect | no effect | — |
| Aim | a light wall on the whole travel; firmer while you aim | click at 20-60% | tick when you start and stop aiming |
| Fire | — | pistol: wall at 30-60% with a clack on every shot; rifle or SMG: a short buzz per bullet | one hit per shot |
| Change weapon (L1) | — | — | short tick |
| In a car | brake: firm wall from 30% | throttle: soft wall from 50%, always lighter than the brake | low rumble |

Nothing resists in the main menu, on a loading screen, in a pause or in a
cinematic. The game reports a phone call as a narrative, like a cinematic, but
you still drive during the call, so the mod checks the pad: if you press a
button or move a stick, the effects stay on.

When you let go, the mod gives the controller back to your DSX profile. The
lightbar shows the state: blue idle, white aiming, red firing, orange in a car.

## Requirements

- Windows, Watch Dogs: Legion on **Ubisoft Connect** (build 1.5.6).
- DSX 3.2 or newer (tested on `3.2.0.13`).
- A DualSense for haptics. A DualShock 4 gets rumble instead.
- In DSX: the **PS4** or **Xbox** profile for this game. PS5 profiles do not
  work: the game does not see that virtual controller.
- In DSX: **Settings → Networking → Mod system**, with the switches on for
  adaptive triggers, lights, and haptics and rumble.

## Install

1. Download `wdlegion-dsx-1.1.1.zip` from the
   [releases page](https://github.com/Haddy18/watchdogs-legion-dsx-mod/releases).
2. Copy `dinput8.dll`, `dsxhelper.exe` and `wdlegion.ini` into
   `Watch Dogs Legion\bin`.
3. Start the game. There is no key to press and no menu to open.

To remove the mod, delete `dinput8.dll` and `dsxhelper.exe` from `bin`.

## Verify

- `%LOCALAPPDATA%\wdlegion-hook.log` and
  `%LOCALAPPDATA%\wdlegion-helper.log` (logging is off by default: set
  `log = 1` in `[general]`).
- DSX Settings → Networking live feed shows packets from the mod.

Keys: `tools/probe.py` shows the controller state and the DSX answer.

## If it does not work

Check these in order. After each change, restart DSX and the game.

1. **DSX Mod system.** In DSX open **Settings → Networking** and turn on **Mod
   system** (and **Incoming UDP** as fallback). Turn on adaptive triggers,
   lights and haptics/rumble. DSX must run before the game.
2. **Right controller profile.** In DSX set the profile for this game to
   **PS4** or **Xbox**. Do not use a **PS5** profile: the game does not see
   that virtual controller.
3. **Disable Steam Input.** On Steam, right-click the game → **Properties →
   Controller → Disable Steam Input**. If the game runs outside Steam, turn off
   Steam controller support in **Steam → Settings → Controller** while testing,
   and any controller option inside the game.
4. **Hide the real controller with HidHide.** Without it the game may see both
   the real DualSense and the DSX virtual pad (double input, spinning camera,
   or no effect). Install HidHide, open its Configuration Client, enable
   **Device Hiding**, select the physical controller, and add DSX and the game
   `.exe` to the Applications tab. Reconnect the pad. Do this once for USB and
   once for Bluetooth.
5. **No other `dinput8.dll`.** The mod itself is `dinput8.dll` in `bin`. If
   another mod uses the same file name there, they overwrite each other. Keep
   only this one or remove the other mod.
6. **Antivirus.** A generic heuristic can flag `dsxhelper.exe`; allow it or
   exclude the game folder. The source is in this repository if you prefer to
   build it yourself.
7. **Close other controller tools.** DS4Windows, reWASD, JoyShockMapper and
   x360ce must not run together with DSX.
8. **Test with a USB cable.** Use a data cable and check Windows sees the pad
   in `joy.cpl`. Haptics need USB; some effects are limited over Bluetooth.
9. **One controller.** Disconnect extra pads, wheels or joysticks, or select
   your DualSense in DSX. The mod sends to controller index `0`.
10. **Same elevation.** If the game runs as administrator, run DSX as
    administrator too.
11. **Check the logs.** Set `log = 1` in `wdlegion.ini`, play once, and check
    the lines listed in [docs/reference.md](docs/reference.md#log).
12. **A DualShock 4** has no haptics; the mod sends rumble instead.
13. **No BattlEye.** The game must not run with BattlEye, as with any mod for
    this game. Online play is at your own risk.

To report a bug, open an issue with the **Bug report** template and send both
logs from the same session as text files. Steps and full details are in
[docs/reference.md](docs/reference.md).

## Settings

`wdlegion.ini` next to `dinput8.dll` holds every number: aim, idle, fire,
vehicle, haptics, lightbar and log. Close the game, edit, start again. See
[docs/reference.md](docs/reference.md#settings).

There is also a Python version, `mod.py`, with the same effects. It runs next
to the game instead of inside it: `python mod.py --debug`.

## Build and contributing

Build and pull request rules are in
[docs/reference.md](docs/reference.md#build). Bug reports and pull requests
are welcome; keep the code, comments and docs in English.

## Credits

- DSX Mod System protocol: [Paliverse/DSX](https://github.com/Paliverse/DSX).
- DSX protocol notes: [docs/dsx-mod-kit.md](docs/dsx-mod-kit.md).

## License

MIT, see [LICENSE](LICENSE).
