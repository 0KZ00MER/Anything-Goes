# Anything Goes

> *No restrictions. Every car is allowed.*

A vehicle mod for **GTA VI on PC** (build 1.0.2.1, Xbox Series build run through Vodka) built on **[VISE](https://github.com/letilav0/vise)**.
The goal: remove the game's "you can't have this one" locks on vehicles.

**Status: research, first success.** A stolen police Coquette D10 can be registered, kept, delivered with its police look and driven into a mod shop (few options, no engine upgrades yet). A registered monster truck gets into the off-road shop too. Other police models are next. Nothing here is packaged for players yet. Back up your saves before trying anything.

## Goals

1. **Police vehicles you can keep.** Steal any police vehicle (cruiser, pickup, anything), register it at Moses' garage, get it delivered by Scooter Bros, and keep its police look.
2. **Modify the unmodifiable.** Let mod shops accept vehicles the game refuses: police vehicles, the monster truck and other "special" vehicles.
3. **An in-game menu** on top of it, once the rest works.

One thing at a time: goal 1 comes first.

## What's in the repo

| Path | What it is |
| --- | --- |
| `scripts/anything_goes_diag.luau` | VISE Luau research tool. **Page Down**: logs what the game knows about the vehicle you're in (police flag, preset, decorators, mod items) to `vise.log`. **Ctrl + Page Down** (Coquette only, lab): applies the police preset, keeps the original paint, removes the tracker the preset adds back. **Shift + Page Down**: gets the vehicle ready for Moses (tracker off, stolen, can be resprayed). |
| `plugin/probe/anything_goes_probe.cpp` | VISE plugin (research build). Logs which questions the game asks about vehicles (tags, stolen, preset, value, police), once per different answer. **Ctrl + Page Up**: tag spoof on/off for the vehicle you're in, off at every start. Your registered vehicles get the spoof by themselves each time the game brings them out. **Page Up**: heavy capture of every native the game's scripts call (60 s at most), written to `AnythingGoes_trace_<n>.txt`. |
| `docs/findings.md` | What we've learned about how the game handles police and registered vehicles. |

## Build

`./build.sh` (needs `pip install ziglang`) builds `build/anything_goes_probe.asi`. Copy it to `<game>/plugins/` and restart the game.

## Install (research tool)

1. Install VISE 0.9.0 in your game folder.
2. Copy `scripts/anything_goes_diag.luau` into `<game>/scripts/`. VISE hot-reloads it.
3. Look for `AnythingGoes diag:` lines in `<game>/vise.log`.

## Rules for this project

- No closed binaries from other mods: everything here is our own code, so it can be fixed.
- No vehicle native is called while the game is loading or during a teleport (that's how another mod froze the game, see `docs/findings.md`).
- Nothing touches the save directly.

## Language

Everything the mod shows or logs in game is in English, for compatibility.

## License

MIT, see `LICENSE`.
