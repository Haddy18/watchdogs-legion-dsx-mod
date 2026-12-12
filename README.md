# Watch Dogs: Legion — DSX mod (adaptive triggers and haptics)

Watch Dogs: Legion has no DualSense support on PC. This mod adds adaptive
triggers and haptics: it reads the controller and what you do in the game, then
sends the effects to [DSX](https://store.steampowered.com/app/1812620/DSX/).

The mod runs inside the game as `dinput8.dll`. A small second program,
`dsxhelper.exe`, sends the packets to DSX.

## What you feel

| Action | Left trigger (L2) | Right trigger (R2) | Haptics |
|---|---|---|---|
| Idle | no effect | no effect | — |
| Aim | a light wall on the whole travel all the time; firmer while you aim (like the brake) | click at 20-60% | tick when you start and stop aiming |
| Fire | — | pistol: wall at 30-60% with a firm clack; rifle: 30-120 Hz buzz at the rate of the shots | one hit when you press |
| Change weapon (L1) | — | — | short tick |
| In a car | brake: firm wall from 30% | throttle: soft wall from 50%, always lighter than the brake | low rumble |

Nothing resists in the main menu, on a loading screen, in a pause or in a
cinematic: the player has no control there.

The game reports a phone call as a narrative, like a cinematic, but you still
drive during the call. So the mod also checks the pad: if you press a button or
move a stick, the effects stay on.

When you let go, the mod gives the controller back to your DSX profile. The
lightbar shows the state: blue idle, white aiming, red firing, orange in a car.

## Requirements

- Windows, DSX 3 beta (tested on `3.2.0.13`)
- A DualSense for haptics. A DualShock 4 has none, so the mod sends rumble
  instead (stronger and coarser).
- In DSX: the **PS4** or **Xbox** profile for this game. The PS5 profiles do not
  work: the game does not see that virtual controller.
- In DSX: **Settings → Networking → Mod system**, with the switches on for
  adaptive triggers, lights, and haptics and rumble.

## Install

1. Download `wdlegion-dsx-1.0.0.zip` from the
   [releases page](https://github.com/Haddy18/watchdogs-legion-dsx-mod/releases).
2. Copy `dinput8.dll`, `dsxhelper.exe` and `wdlegion.ini` into
   `Watch Dogs Legion\bin`.
3. Start the game. There is no key to press.

To remove the mod, delete `dinput8.dll` and `dsxhelper.exe` from `bin`.

To build it yourself:

```bash
cd dll
./build.sh     # MinGW-w64 gcc; install it with: winget install BrechtSanders.WinLibs.POSIX.UCRT
./install.sh   # copies both files into the game's bin folder
```

## What it does

- Waits for the game window, then asks the game's own Lua engine (Domino) for
  the player state every 500 ms: in a car or on foot. No memory scan, nothing
  written to the game.
- Sends the triggers from the pad alone: the game gives no "a menu is open"
  signal, so the mod no longer guesses it. The search for a game function that
  says "the player aims" is in the `scan:` lines.
- Reads the DSX port from `DSX_UDP_PortNumber.txt`, sends `ModId` and asks for
  diagnostics, and uses rumble (type 9) on a pad without haptics.

## Settings

`wdlegion.ini`, next to `dinput8.dll`, holds every number. The mod reads it when
the game starts, so close the game, edit the file, and start again. Delete the
file, or a line, to use the built-in defaults. `0` is off, `1` is on.

| Key | Default | Meaning |
|---|---|---|
| `[general] log` | `0` | write the log file |
| `[general] lightbar` | `1` | set the lightbar colour |
| `[haptics] enabled` | `1` | rumble on shots, aim, weapon switch and the car |
| `[aim] enabled` | `1` | L2 effect while you aim |
| `[aim] mode` | `21` | `21` feedback, `22` weapon, `23` vibration |
| `[aim] start` | `0` | where the wall starts, `0`-`9` |
| `[aim] end` | `6` | where the wall ends, only for mode `22` |
| `[aim] strength` | `5` | how hard the wall is, `0`-`8` |
| `[idle] enabled` | `1` | light wall on L2 when you do not aim |
| `[idle] start` / `strength` | `0` / `4` | same meaning as above |
| `[fire] enabled` | `1` | R2 effect while you aim |
| `[fire] mode` / `start` / `end` / `strength` | `22` / `3` / `6` / `7` | the clack on R2 |
| `[fire] auto` | `1` | an automatic weapon buzzes at the rate of the shots |
| `[vehicle] enabled` | `1` | brake on L2 and throttle on R2 |
| `[vehicle] brake_start` / `brake_strength` | `3` / `5` | brake wall |
| `[vehicle] throttle_start` / `throttle_strength` | `5` / `2` | throttle wall |

A value outside its range is pulled back into the range, and an unknown mode
falls back to the default, so a half-edited file cannot break the mod.

## Log

The log is **off by default**: set `log = 1` in `[general]` to write
`%LOCALAPPDATA%\wdlegion-hook.log` (mod) and
`%LOCALAPPDATA%\wdlegion-helper.log` (packets and DSX replies).
`tools/watch-log.bat` follows the first one. Every user has this switch; it is
not a special build. At each start the old log is kept as
`wdlegion-hook.log.prev`, so a crash does not lose it: after a crash, read the
`.prev` file.

| Line | Meaning |
|---|---|
| `lua: ready (state=...)` | the game's Lua engine was found |
| `lua: car` / `lua: foot` | the answer from the game |
| `rumble: hooked ...` | the game's rumble calls are being followed |
| `lua probe: ...` | other game values, logged when they change |
| `scan: ...` | one-off list of the game's ammo, weapon and aim functions, at start |
| `devices: haptics=yes/no` | which haptic type the pad gets |
| `problem diagnostics: ...` | DSX refused a packet, with the reason |

## Tuning

Use `wdlegion.ini` (see above). The values are also in `dll/effects.c` and
`mod.py` (the Python version), but those need a rebuild or a restart.
`tools/probe.py` shows the controller state and the DSX answer.
`tools/selftest.py` sends one of each instruction.

There is also a Python version, `mod.py`, with the same effects. It runs next
to the game instead of inside it:

```bash
python mod.py --debug
```

## Limits

- The mod asks the game once a second whether you are playing. So after you
  open a menu, the last effect can stay for up to a second before it goes and
  the triggers return to your DSX profile.
- During a cinematic the effects come back if you touch the pad for a few
  seconds, for example to skip the scene.
- No known game function reports a shot or the rounds left. The mod listens to
  the game's own rumble instead: a strong burst is a shot, and the time between
  two bursts sets the buzz of an automatic weapon. The list of game functions
  that answer is in `docs/game-functions.md`.
- The Lua byte patterns match game build 1.5.6 only. A game update needs new
  ones.
- The game must not run with BattlEye, as with any mod for this game.

The DSX protocol notes are in [`docs/dsx-mod-kit.md`](docs/dsx-mod-kit.md).

## License

MIT. See `LICENSE`.
