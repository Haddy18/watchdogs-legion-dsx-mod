## What changes

<!-- What the pull request changes. One change per pull request. -->

## Why

<!-- The bug it fixes, or what it adds. Link the issue if there is one. -->

## Testing

- [ ] `cd dll && ./build.sh` builds without errors.
- [ ] I played it in game with DSX and tried the actions this change touches (aim, fire, car).
- [ ] I updated `wdlegion.ini` comments, the README or `docs/` when the change needs it (new offset, pattern, Lua function or log line).
- [ ] For a game-state or shot-reader change: the build it matches is noted (today 1.5.6), and the build mismatch is handled or logged.
- [ ] If I changed the Python version, `mod.py` runs and gives the same effects.

Logs from the test session (`log = 1`, hook log + helper log):

```
%LOCALAPPDATA%\wdlegion-hook.log
%LOCALAPPDATA%\wdlegion-helper.log
```
