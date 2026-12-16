# Listing the mod in DSX

DSX shows a list of mods under **Installed games → Mods**. The list lives in
[Paliverse/DSX-Mods](https://github.com/Paliverse/DSX-Mods): one folder per mod,
and DSX reads the built catalog
(`https://paliverse.github.io/DSX-Mods/v1/catalog.json`) at most every 6 hours,
or when the user picks **Reload mods**. DSX only links to a mod page; it never
downloads or runs anything.

## What a listing needs

From `CONTRIBUTING.md` in that repository:

- A folder `mods/<id>/` with `mod.json` and, if wanted, `cover.jpg|png|webp|avif`
  (at least 320x180, at most 10 MB; the catalog cuts it to 1280x720). `<id>` is
  3-48 characters of `a-z`, `0-9` and `-`. Nothing else goes in the folder.
- `links.home`: an https page on an allowed host. GitHub is on the list
  (`tools/allowed-hosts.txt`), so the repository or its release page works.
- These listing rules: the mod sends data to DSX over UDP or the mod pipe, it is
  free, the author posts it, and it is hosted on an allowed site.

Our mod meets all of them: it talks to DSX through the mod pipe, with UDP as a
fallback, sends `ModId` and `Diagnostics`, it is free, and the code and the
release are on GitHub.

No download, installer or file fields exist: DSX links to the page only.

## The entry for this mod

`mods/wdlegion-dsx/mod.json`:

```json
{
  "$schema": "../../schema/mod.v1.schema.json",
  "name": "Watch Dogs: Legion DSX",
  "author": { "name": "Haddy18", "url": "https://github.com/Haddy18" },
  "maintainers": ["Haddy18"],
  "games": [{ "name": "Watch Dogs: Legion", "steam_app_id": 2239550, "aliases": ["Watch Dogs Legion"] }],
  "summary": "Adaptive triggers, haptics and the lightbar for Watch Dogs: Legion.",
  "description": "L2 has a light wall on the whole travel all the time, and a firmer wall while you aim. R2 clicks at 20-60% while you aim. While firing, a pistol has a wall at 30-60% with a clack on every shot, and a rifle or SMG gives a short buzz on every bullet. In a car the brake is a firm wall from 30% and the throttle a soft wall from 50%, always lighter than the brake. Haptics cover shots, aim in and out, weapon switch and the car. The lightbar follows the state: blue idle, white aiming, red firing, orange in a car.\n\nThe effects stop in menus, loading screens, pauses and cinematics, and come back when you play again. They stay on during a phone call while you use the pad. Online play is at your own risk: the mod patches the game in memory.\n\nInstall: copy dinput8.dll, dsxhelper.exe and wdlegion.ini into the game's bin folder. The mod is a dinput8.dll proxy, so remove any other dinput8.dll from that folder first. Settings go in wdlegion.ini: modes and strengths. The log is off by default.",
  "note": "Needs DSX 3.2 or newer, with Settings > Networking > Mod system on. Patches the game in memory; online modes at your own risk.",
  "links": { "home": "https://github.com/Haddy18/watchdogs-legion-dsx-mod", "source": "https://github.com/Haddy18/watchdogs-legion-dsx-mod" },
  "features": ["triggers", "lights", "haptics"],
  "transports": ["udp", "pipe"],
  "mod_ids": ["wdlegion-dsx"],
  "requires": { "dsx": "3.2" },
  "status": "listed"
}
```

The Watch Dogs (2014) mod gets its own entry, with its own repository, its own
`mod_ids` (`watchdogs-dsx`) and `games: [{ "name": "Watch_Dogs" }]` with
Steam App ID 243470.

## How to submit

1. Use the form:
   <https://github.com/Paliverse/DSX-Mods/issues/new?template=submit-mod.yml>.
   Once the maintainer accepts it, a pull request with the entry is opened.
2. Or open the pull request yourself: one folder, one pull request, against
   `main` of `Paliverse/DSX-Mods`. The checks run on the pull request; run them
   locally with Python 3.12:
   `python -m pip install --require-hashes -r tools/requirements.txt`,
   `python tools/catalog.py validate`, `python tools/catalog.py diff origin/main`.
3. After the merge the entry is live in minutes, and DSX shows it the next time
   the Mods tab is opened after 6 hours, or on **Reload mods**.

The maintainer reviews every pull request; the target is an answer within 7
days.

## What to change in our code

Nothing in the protocol: `dsx.c` already sends `ModId` and `Diagnostics`, which
is what DSX groups the effects under. Two small things are worth doing before
the listing:

- Keep the `ModId` fixed per game, as it is now (`wdlegion-dsx`, and
  `watchdogs-dsx` in the other project), because the listing declares it.
- Make the repository page say what the mod does and which DSX settings it
  needs; that page is what users open from DSX.
