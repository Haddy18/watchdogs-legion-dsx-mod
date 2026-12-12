# DSX mod kit (protocol v1)

Notes on the DSX modding kit, so this mod stays inside what DSX accepts:

- Kit: <https://github.com/Paliverse/DSX-Mods/tree/main/kit>
- `README.md`: full protocol reference
- `rumble.md`: how type 9 (rumble) behaves over USB and Bluetooth
- `dsx-mod-v1.schema.json`: JSON schema for request packets
- `examples/`: ready-to-send packets
- `DsxModClient.cs`: reference client

DSX is closed source. The kit is the only written contract. When the reply and
this file disagree, the reply wins.

## Transports

| | UDP | Named pipe |
|---|---|---|
| Address | `127.0.0.1` + port | `DSX.Mod.v1` |
| Frame | one datagram | 4-byte little-endian length + UTF-8 JSON |
| Limit | 65,507 bytes | 65,507 bytes per frame |

Both are off by default. The user turns them on in **DSX → Settings →
Networking** ("Incoming UDP", "Mod System").

**Port.** Do not hard-code 6969. DSX writes the port it listens on to
`%LOCALAPPDATA%\DSX\DSX_UDP_PortNumber.txt`; read that file. This mod reads it
and only falls back to 6969 when the file is missing.

The same page has a live feed of the last 100 packets, which is the fastest way
to see what DSX received.

## Packet

```json
{"ModId": "wdlegion-dsx", "Diagnostics": true, "Instructions": [
  {"Type": 1, "Parameters": [0, 2, 22, 2, 6, 6]}
]}
```

- At most 128 instructions per packet, at most 64 parameters per instruction.
- `Type` is the number or the name, any letter case.
- `Parameters[0]` is the controller index (`-1` = the controller selected in
  DSX, a missing value means `0`).
- `ModId` (1-64 chars, `A-Z a-z 0-9 . _ -`) names the mod in DSX and makes the
  rate limits apply per mod.
- `AppId` is the game's Steam id. It is only needed for haptics from game audio.
- `Diagnostics: true` adds a `Diagnostics` array to UDP replies.

## Instructions this mod uses

| Type | Name | Parameters after the index |
|---|---|---|
| 1 | `TriggerUpdate` | side (1 left, 2 right), mode, mode values |
| 2 | `RGBUpdate` | red, green, blue, brightness (optional) |
| 7 | `ResetToUserSettings` | none: gives the controller back to the user's profile |
| 9 | `Rumble` | large 0-255, small 0-255, duration 1-5000 ms |
| 10 | `Haptics` | form, then the form's values |

Trigger modes that matter here (values are `Parameters[3]` onwards; zones run
from 0 to 9):

| Mode | Name | Values |
|---|---|---|
| 0, 20 | OFF | none |
| 13, 21 | RESISTANCE, FEEDBACK | start zone 0-9, strength 0-8 |
| 16, 22 | SEMI_AUTOMATIC_GUN, WEAPON | start 2-7, end start+1..8, strength 0-8 |
| 17, 23 | AUTOMATIC_GUN, VIBRATION | start 0-9, amplitude 0-8, frequency 1-255 Hz |
| 24 | SLOPE_FEEDBACK | start 0-8, end start+1..9, start strength 1-8, end strength 1-8 |
| 25 | MULTIPLE_POSITION_FEEDBACK | ten strengths 0-8, zone 0 first |

Mode 24 (slope) left a dead margin at the start of the travel in the game.
Mode 25 wants ten fixed strengths, so it is not needed for one steady wall.
The aim uses mode 21 from zone 0 with one fixed strength (`{0,5}`): resistance
on the whole travel, sent once and only repeated to keep it alive, like the
brake.  Sending a new strength for each level of the press is what made the
aim flicker.

Mode 22 is the one for a pistol: a wall with a stop inside it. Mode 17/23 is
the one for a rifle or SMG: a wall that buzzes while the trigger stays down.
A strength of 0 turns the effect off without a diagnostic.

## Timing rules

- Haptics: one change every 20 ms per mod. Changing the waveform, frequency or
  routing, or stopping, is limited to one per second per controller.
- Rumble: one motor change every 20 ms per controller.
- Audio: one play every 50 ms per mod.
- Every valid packet, even `GetDSXStatus` (type 0), keeps the mod's changes
  alive. Without packets DSX drops them about 60 seconds after the last one.
- A change from a second mod on the same controller replaces the first one.

## Reply

```json
{"Status": "DSX Received UDP Instructions", "isControllerConnected": true,
 "BatteryLevel": 80,
 "Devices": [{"Index": 0, "DeviceType": 2, "IsSupportAT": false,
              "IsSupportRumble": true, "IsSupportHaptics": false}],
 "Diagnostics": []}
```

`Devices[]` lists the controllers and what each one can do: `IsSupportAT`
(adaptive triggers), `IsSupportRumble`, `IsSupportHaptics`, `IsSupportLightBar`,
`IsSupportSpeaker`. Read those flags; do not guess from the device name.
`DeviceType` over UDP is a number: 0 DualSense, 1 Edge, 2 DualShock 4 v1,
3 DualShock 4 v2, 4 DualShock wireless adapter, 12 Xbox 360, 13 Xbox One S.

## Diagnostics codes

| Code | Meaning |
|---|---|
| `InvalidPacket` | not JSON, no `Instructions`, or a limit exceeded |
| `InvalidInstruction` | not an object, or a missing or unknown `Type` |
| `InvalidParameter` | bad or out-of-range value |
| `NoController` | that index is not connected |
| `NotActivated` | DSX cannot drive a controller right now |
| `Unsupported` | that controller has no such output (for example triggers on a DS4) |
| `RateLimited` | too soon after the last change |
| `DisabledByUser` | the user turned that group off in Settings → Networking |
| `InvalidIdentity` | bad `ModId` or `AppId` |

## What this mod does today

- Reads the port from `DSX_UDP_PortNumber.txt` (fallback 6969) and sends to
  `127.0.0.1`, one packet per effect.
- Every packet carries `"ModId": "wdlegion-dsx"` and `"Diagnostics": true`.
- The helper reads the status reply: `IsSupportHaptics` picks `Haptics` (10) or
  `Rumble` (9), and every `Diagnostics` entry goes to `wdlegion-helper.log`.
- Uses `TriggerUpdate` (1), `RGBUpdate` (2), `ResetToUserSettings` (7),
  `Rumble` (9) and `Haptics` (10).
- Keeps the triggers alive by re-sending them every 200 ms while they apply.
- Uses mode 21 (feedback) for the aim, `{0,6}`: a steady wall on the whole
  travel, like the brake (`{3,5}`) but from the first millimetre and a little
  firmer.  On foot L2 keeps a lighter wall (`{0,4}`) when not aiming, so the
  trigger never drops back to the DSX profile during a press.  The strength
  never changes while the trigger is held, so the trigger is not re-armed and
  cannot flicker.
- The aim is a latch, not a threshold: it starts at L2 40, stays at least
  350 ms, and ends only after L2 falls below 12 for 90 ms.  An earlier build
  started the effect at L2 6 and the light at L2 30; the analog value sits on
  those lines, and the resistance moves it again, so both toggled many times a
  second.  That was the flicker.
- Uses mode 22 (`{2,6,5}`) for a pistol: a click at 20-60 %.  When the game's
  own rumble shows gaps under 170 ms, the weapon is automatic and the fire
  trigger uses mode 23: zone 1, amplitude 8, and a frequency of `1000 / gap`
  Hz (10 Hz until the first gap is measured).

## Left open

- `AppId` stays empty: it is only needed for haptics made from game audio.
- Named pipe first, UDP second: the pipe needs "Mod System" on in DSX, the UDP
  path needs "Incoming UDP".  With neither on, DSX drops the packets silently
  and the diagnostics never reach us because there is no reply.
