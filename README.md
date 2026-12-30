# Anything Goes

> *No restrictions. Every car is allowed.*

Steal a police vehicle or a taxi in **GTA VI on PC**, register it at Moses' garage and keep it. Scooter Bros delivers it with its police or taxi look, and you can sell it like any other car.

Single-player mod for game build **1.0.2.1** (Xbox Series build), built on **[VISE](https://github.com/letilav0/vise)**. 1.1.0 was last tested with Tequila and VISE 1.2.1. Earlier tests used Vodka and VISE 0.9.0 and 0.9.7.

## How to use it

1. Steal a police vehicle or a taxi and stay in it.
2. Press **Page Down** before you register it. A message tells you whether it can be kept.
3. Drive it to Moses and register it. You need a free garage space.

If you register it without pressing Page Down first, the game may accept it without keeping it: white icon on the map, not in the Scooter Bros app. Press Page Down in it, then register it again.

The agency or county doesn't matter: it's only the livery.

## Install

1. Install VISE in your runner's folder, the one that holds the `plugins` and `scripts` folders. With Tequila, that's the folder that contains `tequila-launcher.exe`.
2. **Back up your save.**
3. Close the game and unzip `AnythingGoes-1.1.1.zip` into that folder, over the older files if you had an older version. It adds `plugins/anything_goes.asi` and `scripts/anything_goes.luau`.
4. Start the game.

To uninstall, delete these two files. Sell your registered police vehicles and taxis first: we haven't tested what happens to them without the mod.

## Vehicles

| | |
| --- | --- |
| **Tested in game** | Invetero Coquette D10, Vapid Lowline, Vapid Montagne, Vapid Stanier G2 (police and taxi), Bravado Gauntlet Hellfire (unmarked version, registration only so far), Bravado Sojourn (taxi, registration only so far) |
| **Should work, not tested yet** | '07 Bravado Buffalo, '19 Bravado Buffalo, '95 Bravado Bison 900, '98 Declasse Burrito, Bravado Bison 1800, Declasse Granger, Dinka Verus, Dundreary Landstalker XL, Mer-Can Blast, Pegassi Tempesta, Vapid Aleutian, Western Sovereign 107. Taxis: Declasse Granger, Karin Allander, Karin Vivanite |
| **Can't be kept yet** | '92 Mammoth Patriot, '99 Interstate Stockade, Airgator Airboat 09, Brute Police Riot, Buckingham Police Maverick, Decker Crake, Dingus Como, Dingus Garda, Hauners Brigade, L35P, Rugger Rhode |

The last group has no civilian version in the game that the garage would accept, so the mod refuses them. The '80 Interstate Yankee tow truck isn't supported either: Moses' door stays shut in front of it, most likely because of its size. Details in [`docs/police-vehicles.md`](docs/police-vehicles.md).

**Tried one that isn't tested yet?** Open an issue with the vehicle's name, whether it registered, and whether it was delivered with its police or taxi look. If it failed, add the `AnythingGoes` lines of `vise.log`.

## Known limits

- Mod shops let your police vehicles in (not tried with a taxi) but offer few options and no engine upgrades. The specialist has nothing for them.
- Other mods that unlock Moses' garage or change how vehicles are registered may conflict: vehicles can then look registered without being kept.

## Next

1. Engine upgrades on police vehicles.
2. Other vehicles the game refuses, like the monster truck and the tow truck.
3. An in-game menu.

## How it works

Police vehicles and taxis have their own mod kit, with tags that Moses and the mod shops turn away. For your vehicles only, the plugin hides those tags and answers with the kit of the civilian version of the same model. The vehicle itself keeps its own kit. The mod never writes to the save file. The game does save the vehicles you register.

The full research is in [`docs/findings.md`](docs/findings.md).

## Build

`pip install ziglang`, then `./build.sh`. It builds the mod, its zip, and a research plugin that logs the game's questions about vehicles (`plugin/probe/`). Never install both plugins at once. Research scripts: `scripts/anything_goes_diag.luau`, `tools/anything_goes_catalog.luau`.

Contributions are welcome. Three rules: no closed binaries from other mods, no vehicle native while the game is loading or teleporting, and all in-game text in English.

## License

MIT, see `LICENSE`. Not affiliated with Rockstar Games or Take-Two Interactive.
