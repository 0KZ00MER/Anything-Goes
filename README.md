# Anything Goes

> *No restrictions. Every car is allowed.*

A vehicle mod for **GTA VI on PC** (build 1.0.2.1, Xbox Series build run through Vodka) built on **[VISE](https://github.com/letilav0/vise)**.
The goal: remove the game's "you can't have this one" locks on vehicles.

**Status: testing, no release yet.** Tested in game with the police Coquette D10: steal it, register it, have it delivered with its police look, sell it. The police Lowline registers too. The same method is now in place for 17 police vehicles (`docs/police-vehicles.md`), the other 15 are being tested. 11 more police vehicles (Riot, Maverick, boats...) have no civilian version in the game and can't be kept yet. Upgrades on police vehicles are limited. Back up your saves before trying anything.

## How to use it

1. Steal a police vehicle and stay in it.
2. Press **Page Down**. A message tells you whether the vehicle can be kept.
3. Take it to Moses and register it. You need a free garage space.

## Goals

1. **Police vehicles you can keep.** Steal any police vehicle (cruiser, pickup, anything), register it at Moses' garage, get it delivered by Scooter Bros, and keep its police look.
2. **Modify the unmodifiable.** Let mod shops accept vehicles the game refuses: police vehicles, the monster truck and other "special" vehicles.
3. **An in-game menu** on top of it, once the rest works.

One thing at a time: goal 1 comes first.

## What's in the repo

| Path | What it is |
| --- | --- |
| `scripts/anything_goes.luau` | The mod's script. **Page Down** gets the vehicle you're in ready for Moses (tracker off, stolen, can be resprayed) and shows the messages. |
| `plugin/probe/anything_goes_probe.cpp` | The mod's VISE plugin, still a research build. On the same **Page Down**, makes the game take that one vehicle for its civilian version; your registered vehicles get the same by themselves. Also logs the game's questions about vehicles. **Ctrl + Page Up**: spoof off. **Ctrl + Shift + Page Up**: heavy capture of every native (60 s, slows the game down). |
| `scripts/anything_goes_diag.luau` | Research tool. **Ctrl + Page Down**: logs what the game knows about a vehicle. Read-only. |
| `tools/anything_goes_catalog.luau` | Research tool. Dumps the game's list of vehicle kits to `vise.log`. The game's base address inside must be set for each session. |
| `docs/police-vehicles.md` | Every police vehicle in the game and its civilian version. |
| `docs/findings.md` | What we've learned about how the game handles police and registered vehicles. |

## Build

`./build.sh` (needs `pip install ziglang`) builds `build/anything_goes_probe.asi`. Copy it to `<game>/plugins/` and restart the game.

## Install (testers)

1. Install VISE 0.9.0 in your game folder.
2. Copy `build/anything_goes_probe.asi` into `<game>/plugins/` and `scripts/anything_goes.luau` into `<game>/scripts/`.
3. Restart the game.

## Rules for this project

- No closed binaries from other mods: everything here is our own code, so it can be fixed.
- No vehicle native is called while the game is loading or during a teleport (that's how another mod froze the game, see `docs/findings.md`).
- Nothing touches the save directly.

## Language

Everything the mod shows or logs in game is in English, for compatibility.

## License

MIT, see `LICENSE`.
