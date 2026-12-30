# Police vehicles in the game (build 1.0.2.1)

Every vehicle kit with the `police` tag (`0x79FBB0C5`), read from the game's own list of 367 kits (`tools/anything_goes_catalog.luau`, 2026-12-22). The kit is the vehicle's collection item. There is **one police kit per model**: agencies and counties only change the livery.

"Can be kept" means the same model also has a kit without any lock tag, which the mod gives to the game instead. See the last column for what has been tested in game.

## Can be kept

| Vehicle | Model name | Police kit | Civilian kit | Parts, police / civilian | Tested in game |
| --- | --- | --- | --- | --- | --- |
| '07 Bravado Buffalo | `buffalo` | `0xF2ECAA9D` | `0x8FC5D841` | 18 / 112 | no |
| '19 Bravado Buffalo | `buffalo6` | `0xD5B0C1FB` | `0xE61A7EEB` | 52 / 103 | no |
| '95 Bravado Bison 900 | `bison900` | `0xD64503B7` | `0x55A7A961` | 17 / 229 | no |
| '98 Declasse Burrito | `burrito` | `0x07EF3140` | `0xB662C1F3` | 18 / 312 | no |
| Bravado Bison 1800 | `bison1800` | `0x70612BE3` | `0xB15D46FF` | 80 / 157 | no |
| Bravado Gauntlet Hellfire | `gauntlet4` | `0x672D55BC` | `0x90680C90` | 30 / 107 | registered, delivered, offered for sale (unmarked version, 1.1.1) |
| Declasse Granger | `granger` | `0xEFA1BC7E` | `0x1456E9C9` | 34 / 114 | no |
| Dinka Verus | `verus` | `0x0CC920FF` | `0xAB6613EB` | 10 / 59 | no |
| Dundreary Landstalker XL | `landstalker2` | `0xFA0FA8ED` | `0x31976EFF` | 26 / 82 | no |
| Invetero Coquette D10 | `coquette4` | `0x40AAA8F5` | `0xC5D61E8B` | 9 / 117 | registered, delivered, sold |
| Mer-Can Blast | `blast` | `0x4990D39E` | `0x49A3D05B` | 25 / 36 | no |
| Pegassi Tempesta | `tempesta` | `0xBADBDC96` | `0xC26DB349` | 7 / 144 | no |
| Vapid Aleutian | `aleutian` | `0x186742C0` | `0xDA5C6966` | 6 / 54 | no |
| Vapid Lowline | `lowline` | `0x5542604E` | `0xA547B790` | 34 / 104 | registered, sold |
| Vapid Montagne | `montagne` | `0x3EB95635` | `0x9B6022CF` | 51 / 99 | registered, delivered |
| Vapid Stanier G2 | `stanierg2` | `0xE94C8542` | `0x4F76927A` | 70 / 115 | registered, delivered (1.0.0, Vodka 0.9.0) |
| Western Sovereign 107 | `sovereign107` | `0x685CBD1E` | `0x6C8CF20D` | 22 / 84 | no |

## Not yet: no civilian kit

| Vehicle | Model name | Police kit |
| --- | --- | --- |
| '92 Mammoth Patriot | `patriot3` | `0x4AA3E1C7` |
| '99 Interstate Stockade | `stockade` | `0x9E5792E8` |
| Airgator Airboat 09 | `airgator` | `0x015A4C8B` |
| Brute Police Riot | `riot` | `0x9A153EB0` |
| Buckingham Police Maverick | `polmav` | `0x0F10E079` |
| Decker Crake | `crake` | `0xAA075CF9` |
| Dingus Como | `dinghy` | `0x7E85FC82` |
| Dingus Garda | `coastguard` | `0x6E7BB6C7` |
| Hauners Brigade | `brigade` | `0x96948428` |
| L35P | `lurepredator` | `0x24746B27` |
| Rugger Rhode | `rhode` | `0x713D7D65` |

## Taxis (1.1.0)

Same method: the taxi kit has the `taxi` tag (`0xC703DB5F`) and the mod shop lock (`0xD21F1E31`), and the same model has a civilian kit.

| Vehicle | Model | Taxi kit | Civilian kit | Tested in game |
| --- | --- | --- | --- | --- |
| Bravado Sojourn | `0xAFB9906D03F76A66` | `0x000EFAC4` | `0xAF55A8FB` | registered (1.1.0, Tequila, VISE 1.2.1) |
| Declasse Granger | `0x1226EFAFEE3CCE80` | `0x9AC32B0F` | `0x1456E9C9` | no |
| Karin Allander | `0xF6A2671DB763F034` | `0x44D11AD0` | `0x15F4283D` | no |
| Karin Vivanite | `0xBCAF15C845737BDD` | `0xD147010D` | `0xFA671EFE` | no |
| Vapid Stanier G2 | `0xBF0A70C52349C98F` | `0xC9034744` | `0x4F76927A` | registered, delivered, sold (research build 0.10.0, VISE 0.9.7) |

## Tried and left out

- **'80 Interstate Yankee tow truck** (model `0x3F0D910B190DB6FC`, single kit `0xFC6A76CB`): Moses' door stays shut, see "Moses' door and the tow truck" in `findings.md`.
- **Vapid Guardian TX2** (single kit `0x019B0403`): not tried.
