# Findings

Game: GTA VI PC 1.0.2.1 (Xbox Series build via Vodka), VISE 0.9.0. Notes from in-game tests.

## Police vehicles can't be registered

- A police Coquette (`coquette4`, model `0x96F79E5E3405B7E9`) goes through Moses' Register screen (price "Free") but **never shows up in Scooter Bros**, with a free slot available.
- A civilian car registered the same way shows up everywhere. The block is police-specific.

## Police status comes from the vehicle preset

Read with `scripts/anything_goes_diag.luau`:

| | Registered car (Mamba GT) | Civilian Coquette | Police Coquette |
| --- | --- | --- | --- |
| `VEHICLE::_IS_LAW_ENFORCEMENT_VEHICLE` | 0 | 0 | **1** |
| `VEHICLE::_GET_PREDEFINED_VEHICLE_HASH(v, false)` | 0 | 0 | **`0xA5088879`** |
| decorator `0x8966D371` | `0x9703CC21` | 0 | **`0xA5088879`** |
| decorator `0x45EEBD7D` | set | set | set |
| `ENTITY::_GET_INVENTORY_HASH_FROM_ENTITY` | `0x039094F0` | `0x039094F0` | `0x039094F0` (generic, not "owned") |
| tracker slot | none | `ADVANCED_TRACKER` | `ADVANCED_TRACKER` |

- `0xA5088879` is a **vehicle preset** (`_GET_VEHICLE_PRESET_MAKE_ITEM` returns `0x122368C7`), not a vehicle setup (`_BAKE_VEHICLE_SETUP_FROM_DATA` returns 0).
- `VEHICLE::_APPLY_VEHICLE_PRESET_BY_HASH(civilian_coquette, 0xA5088879)` gives it the police decals and lightbar **and flips `_IS_LAW_ENFORCEMENT_VEHICLE` to 1**. The police flag follows the preset.
- The preset also replaces the paint (black), clears the paint slots and adds the advanced tracker item back.
- Adding paint items with `_ADD_MOD_ITEM_TO_VEHICLE(v, item, false)` after the preset didn't take (to be re-checked).

## Workaround that already works

1. Register a **civilian** Coquette at Moses.
2. Apply the police preset (Ctrl + Page Down in the diag script).
3. Store it, request it with Scooter Bros: **it comes back with the full police equipment** and stays registered.

Side effects: mod shops refuse it afterwards (police flag), paint goes black, the advanced-tracker UI comes back (inactive).

## Moses' gate: the tracker

Captured with the probe's Page Up tracer in front of Moses' garage (police Coquette, gate stays shut):

- `VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE(vehicle, TRACKER 0x8C570222)` is called about 6 times a second and returns `0xBCD8A25F` (`ADVANCED_TRACKER`). Moses only takes advanced trackers off after chapter 4, so the gate stays shut.
- Also polled: `DECORATOR::DECOR_EXIST_ON(vehicle, 0x4B4CB035)` (0) and `VEHICLE::_DOES_VEHICLE_HAVE_ANY_TAG` (0).
- `VEHICLE::_IS_LAW_ENFORCEMENT_VEHICLE` is **not** called by the gate.
- Removing the tracker item (`_REMOVE_MOD_ITEM_FROM_VEHICLE`) is what let the police Coquette in earlier. Shift + Page Down in the diag script does it.
- Driving a registered police-preset car past police: no reaction. The police don't care about the police flag of a car you own.

## Inside Moses' garage (2026-12-21, evening)

- A real police Coquette with its tracker removed gets through the gate, but Moses offers neither Register nor Sell.
- The registered civilian Coquette that got the police preset afterwards can't be sold from storage either. So the preset also blocks selling.
- Two tracer captures inside the garage show no question about the police car except its driver seat: the decision is taken **on the way in**, before the capture started. `_IS_LAW_ENFORCEMENT_VEHICLE` was not called by the game at all.
- With "All Vehicle Unlock & Register" installed, the same car did reach Register. That mod also marked the car stolen, set `SET_CAN_RESPRAY_VEHICLE` and answered "no" to `_DOES_VEHICLE_HAVE_ANY_TAG` at Moses. Our car was `stolen 0`.

To test, one at a time:
1. Shift + Page Down (diag script): tracker off, stolen, can be resprayed. **Result: still no Register, no Sell.** The car was already `stolen 1`, so stolen is not the cause. (The respray read-back stayed 0, but the native used to read it, `0x72A056E47F0055EC`, is named `_IS_VEHICLE_SLIDING` in VISE's map, so it proves nothing.)
2. Ctrl + Page Up (probe 0.3.0): `_DOES_VEHICLE_HAVE_ANY_TAG` answers "no" for the marked vehicle only. **Result: Register's "This vehicle cannot be registered" is gone.** Only "not enough garage space" was left. So Register is blocked by a **vehicle tag**, not by the police flag, and this native is where the game asks.

Still open:
- With a free slot, the tag spoof gets a real police Coquette through Register, but it **doesn't show up in Scooter Bros** and the map calls it a temporary vehicle. Same as on the first day.
- Working theory: the collection item. `VEHICLE::_GET_CURRENT_VEHICLE_ITEM` gives `0x40AAA8F5` for the police Coquette. Another item, `0xC5D61E8B`, has the same `GET_VEHICLE_MODEL_VALUE` and is probably the civilian Coquette (to be confirmed with Page Down in one). A civilian car registered first and turned into a police car afterwards does stay in the collection. Probe 0.5.0 gives the civilian item for the marked vehicle.
- Sell still says "This vehicle can't be sold", with the spoof on, and so does the registered Coquette with the police preset. Selling goes through another check. (It worked later the same night, see below.)

## It works: a stolen police Coquette in the collection (2026-12-22, probe 0.6.0)

A real police Coquette taken from the street, registered at Moses, shows up in Scooter Bros and is delivered with its police version (`_GET_CURRENT_VEHICLE_ITEM` = `0x40AAA8F5`). Steps: tracker off (Shift + Page Down), spoof on (Ctrl + Page Up), Register. What the log shows, in order:

1. `_DOES_VEHICLE_HAVE_ANY_TAG` -> 1, answered **0**. Without it: "This vehicle cannot be registered".
2. `_GET_CURRENT_VEHICLE_ITEM` -> `40AAA8F5`, answered **`C5D61E8B`** (civilian Coquette). Without it the car ends up as a "temporary vehicle".
3. `_INVENTORY_COMMIT_ITEM_CHANGE`, `_INVENTORY_SET_TRANSACTION_INFO`: the entry is created.
4. `_SET_ITEM_FOR_ENTITY`: the car is linked to its new entry. The next delivery links the new car to that same entry.

Both answers are needed only while registering. Selling, same session, at Moses with the spoofed police Coquette in the garage: the older Coquette (registered as a civilian, police preset added afterwards) was sold, and the newly registered one was offered for sale too. Both had been refused earlier, when the spoof only hid the tags or was off.

Guess, not tested: Moses judges the car you drove in with, and refuses the whole Sell menu when it's a police car. The older Coquette itself was never spoofed, so its own police look didn't stop the sale. To check: sell a police car after driving in with a civilian one and the spoof off.

Probe 0.7.0 gives the same two answers for every registered vehicle that is out, found through `_SET_ITEM_FOR_ENTITY` (link on delivery and registration, empty entry when put away). The entry already holds the civilian item, but the car itself derives its item from its police preset each time, so the spoof has to be applied each time too. Works in game.

To do: civilian items for the other police models (Page Down in the police version, then in the civilian one), and what to do with police-only models.

## Mod shops accept the registered police car (probe 0.7.0)

With the automatic spoof, the registered police Coquette gets into a mod shop and can be modified (few options, reported in game). The shop asks `_DOES_VEHICLE_HAVE_ANY_TAG(car, {0xD21F1E31})`: the game says 1, the probe answered 0.

Tag names are lowercase joaat hashes. The tag list is a script array: count at +8, tags from +0x28.

| Tag | Name | Asked by |
| --- | --- | --- |
| `0x79FBB0C5` | `police` | Moses, Register |
| `0x71F14BE8` | `emergency` | Moses, Register |
| `0xD21F1E31` | unknown | mod shop |
| `0xCD9A9A65`, `0x6910F770`, `0x41F5C8C8` | `motorcycle`, `boat`, unknown | asked about street cars |
| `0xAD0E5E09` | probably `no_storage` | when a registered car is brought out |
| `0x51989E3E` | unknown, 1 on the Marshall, 0 on the Mamba GT | when a registered car is brought out, probably the mod shop too |

The registered Marshall (monster truck, model `0x218ED6596DF2B209`) had been refused by the off-road shop ("can't be modified"). With probe 0.7.0 it gets in. The only answer the probe changed on it is `0x51989E3E` (1 -> 0), so that tag is most likely its lock. The log keeps one line per different answer, so the shop's own question isn't separated from the one asked at delivery.

Probe 0.7.0 answered "no" to every tag question, so it also hid `no_storage` on the Mamba GT, which isn't a lock. 0.7.1 only answered for `police`, `emergency` and `0xD21F1E31`; 0.8.1 adds `0x51989E3E`.

### Marshall in the mod shop: upgrades shown, never bought (capture, 2026-12-22)

The engine levels are listed, clicking one does nothing for the player. What the scripts do:

1. The levels are kits: `40EA4741`, `FB44BBF7`, `EC0F1D8C`, `165D7228`.
2. Going over a level swaps the real parts on the car (`_REMOVE_MOD_ITEM_FROM_VEHICLE` / `_ADD_MOD_ITEM_TO_VEHICLE`, about 10 to 15 items): a preview, and it is applied.
3. On the click the script reads the price of `165D7228` (`_ITEMDATABASE_GET_ACQUIRE_COSTS_COUNT`, `..._BY_INDEX`, price modifiers), the player's money, and the kit's place in the car's own entry (`_ITEMDATABASE_GET_DEFAULT_ITEM_SLOT` -> `A1212100`, `INVENTORY_GET_CHILDREN_IN_SLOT_COUNT` -> 0).
4. Then nothing: no `_INVENTORY_COMMIT_ITEM_CHANGE`, no `_INVENTORY_SET_TRANSACTION_INFO`. **The purchase is dropped before it starts.**

No tag question comes up at the click, so this is another kind of check.

Compared with a civilian Coquette D10 whose engine level (`E76C57BE`, $7,200) was bought in full:

- Same start for both: preview, price, wallet.
- The Coquette then goes straight to `_INVENTORY_VALIDATE_ITEM_LIST`, `_INVENTORY_CREATE_ITEM_COLLECTION_BY_SLOT`, `_INVENTORY_SET_TRANSACTION_ITEM_COLLECTION_INFO`, `_INVENTORY_APPLY_ITEM_COLLECTION`, and pays.
- The Marshall takes another branch: the script looks for the kit it thinks is fitted (`FB44BBF7`) in the car's own inventory entry (slot `A1212100`), finds **0**, prepares `165D7228` for the same slot, and stops.

### What can be upgraded, tested in game (2026-12-22)

| Vehicle | Mod shop |
| --- | --- |
| Civilian car, not registered | everything |
| Civilian car, registered | everything |
| Police car, not registered | refused |
| Police Coquette, registered, spoofed | gets in, few options, no engine upgrade, nothing at the Coquette specialist |
| Marshall, registered, spoofed | gets in, engine levels listed, buying one does nothing |

So registering isn't what blocks upgrades. The police Coquette and the Marshall look like two different problems: missing options for one, a dropped purchase for the other.

Marshall, reported in game (no capture): after clicking around, putting the **stock engine** back did go through, with its transaction. The car had come with a stage 1 or 2 engine. That fits the capture: the shop lists `40EA4741`, `FB44BBF7`, `EC0F1D8C`, `165D7228` in that order, the fitted one was the second, `FB44BBF7`, and the script stopped right after not finding it in the car's entry. Theory: the shop won't replace an engine that the entry doesn't hold. To test: with the stock engine back, buy a level again.

Police Coquette against civilian Coquette, one capture each in the mod shop (2026-12-22):

| | Marshall | Civilian Coquette | Police Coquette |
| --- | --- | --- | --- |
| Part slots the shop goes through | 142 | 179 | **128** |
| Engine slot `0x1324C9DA` | yes | yes | **no** |

59 slots of the civilian car never come up for the police one, the engine among them; 8 come up only for the police one (`0x03BC4FB4` is a menu with three choices). The menus opened weren't the same in both captures, so the exact counts are rough, but the engine slot is missing from the very first listing. No tag or other yes/no question decides it: the shop asks the game for the vehicle's slots and doesn't get them. So answering a question differently won't bring them back.

Most likely cause: the fitted **mod kit** (VISE docs: hash at mod component `+0x2E0`, set by `VEHICLE::SET_VEHICLE_MOD_KIT`, read by `_GET_MOD_SLOTS_FOR_VEHICLE` and `_GET_MOD_KIT_ITEMS`), changed by the police preset. Next step, read-only: compare the kit of both cars. Then try the civilian kit on the police car and see whether the lightbar and decals stay.

Lead for the specialist: a civilian Coquette is asked for the tags `{0x18C3233D, 0xBA36579A}` near the specialist and answers 1. Not seen yet on the police one.

The police Coquette has fewer options than the civilian one, and its card says "Specialist: None" where the civilian one has a specialist. Not captured yet.

## The vehicle item is the mod kit (2026-12-22)

`_GET_CURRENT_VEHICLE_ITEM` returns the vehicle's fitted **mod kit**: the items we collected (`0xC5D61E8B`, `0x40AAA8F5`...) are keys of the game's kit list (`g_ModKitCatalog`, RVA `0x0A922F20`, layout in VISE's docs). Read live and read-only with `tools/anything_goes_catalog.luau`: 367 kits, 327 models.

- Each kit record holds its model, its parts and its **tags**. The tags of `_DOES_VEHICLE_HAVE_ANY_TAG` come from there: police `0x79FBB0C5` and the mod shop lock `0xD21F1E31` are on the police kits and not on their civilian versions.
- There is one police kit per model, whatever the agency. Full list in `docs/police-vehicles.md`: 28 police kits, 17 with a civilian version.
- This explains the upgrades: the civilian Coquette kit has 117 entries in its first parts list and the specialist tag `0x18C3233D`, the police one has 9 and no such tag. To try for upgrades: `SET_VEHICLE_MOD_KIT` with the civilian kit on the police car (does the lightbar stay?).
- Probe 0.9.0 uses that list instead of looking the civilian item up by model.

## Collection items per model

| Model | Civilian item | Police item |
| --- | --- | --- |
| Coquette D10 (`0x96F79E5E3405B7E9`) | `0xC5D61E8B` | `0x40AAA8F5` |
| Buffalo '19 (`0x006FB8715D528CAE`) | `0xE61A7EEB` (not registered yet) | `0xD5B0C1FB` (state trooper) |

The Buffalo '19 has a police version per agency (state trooper, Leonida and Vice City counties...), probably each with its own item. Probe 0.8.0 therefore looks the civilian item up by **model**, for any vehicle `_IS_LAW_ENFORCEMENT_VEHICLE` says yes to, whatever its item. One line per model covers all its liveries. A police model that isn't in the table gets a warning in the log. Not tested in game yet. To check: that another agency's Buffalo reports the same model (`0x006FB8715D528CAE`).

## Taxis (2026-12-23, probe 0.10.0, VISE 0.9.7)

A stolen Stanier G2 taxi was registered, delivered as a taxi and sold. The car keeps its taxi kit `0xC9034744`; the game is answered with `0x4F76927A`.

Register also asks `_DOES_VEHICLE_HAVE_ANY_TAG(car, {0xBBE92A6F})`: 1 on the taxi, 0 on a civilian car. The probe hides every tag of the marked vehicle, the released plugin only those in `kLockTags`, so `0xBBE92A6F` was added there in 1.1.0 to give the same answers as in the test. Its name is unknown and it isn't among the kit tags read from the catalog. Whether it blocks Register by itself wasn't tested.

## Registered but not kept (2026-12-30, 1.1.1, VISE 1.2.1)

Reported by a player: police cars called "already yours" by the mod, with a white icon on the map and missing from Scooter Bros. Reproduced with an unmarked Gauntlet Hellfire, tags hidden but its own kit left visible:

- Register goes through with no payment and no "is registered" message, `_SET_ITEM_FOR_ENTITY` is never called, and the game still sets decorator `0x05C88851` to true. So that decorator alone doesn't prove a vehicle is kept.
- Page Down (1.1.1) sees its own kit still answered, clears the decorator and marks the car. Registering again is paid, confirmed, linked to an entry, and the car shows up in Scooter Bros.

The unmarked preset (`0x01C36064`) has the same police kit as the marked cars, `0x672D55BC`. How the player got past Register without the mod isn't known; another mod that hides the tags would do it.

## Moses' door and the tow truck (2026-12-23)

A spawned '80 Interstate Yankee, marked, doesn't get in: the door stays shut. A civilian car spawned the same way gets in, so spawning isn't the cause. Capture in front of the door, about 4.5 times a second: decorator `0x4B4CB035` (0), tracker slot (0), trailer, cargobob, tow truck and attached entities (all 0), then `GET_ENTITY_MODEL` and **`MISC::GET_MODEL_DIMENSIONS`**, and nothing more about the vehicle. No tag question was logged there. Most likely the truck is refused for its size; the limit itself wasn't measured.

## How the game keeps registered vehicles

- Not under the vehicle item: `_INVENTORY_GET_ITEM_QUANTITY_WITH_ITEMID` finds 0 for the civilian Coquette and the Mamba GT items although both are registered.
- Each registered car has its own entry in the character's inventory (`0xC0000002` Jason, `0xC0000003` Lucia). When the game brings the car out, `INVENTORY::_SET_ITEM_FOR_ENTITY(inventory, car, entry)` links the two; the entry is 16 bytes (`0x80000000`, 64-bit id). Registering goes through `_INVENTORY_COMMIT_ITEM_CHANGE`, `_INVENTORY_SET_TRANSACTION_INFO` and `_INVENTORY_MOVE_INVENTORY_ITEM`. Source: Real Garages VI, `docs/research/trunk-stash.md` (labs 10 to 12).
- The entry is one per car: four registered cars brought out in one session had four different ids.
- `_REMOVE_INVENTORY_ITEM_BY_GUID(0xC0000003, entry)` returns 0 and removes nothing. Another way is needed.
- Before the game brings a registered car out it asks `GET_VEHICLE_MODEL_VALUE` with the entry's item. For normal cars that item equals the `_GET_CURRENT_VEHICLE_ITEM` of the car that then appears (`EEC3D166`, `69A659DE`). For the Coquette registered as a civilian and turned into a police car afterwards, the entry's item is **`0xC5D61E8B`** while the car itself reports **`0x40AAA8F5`**. So `0xC5D61E8B` is the civilian Coquette's item, and it's the one the collection accepts.

## Plan for the real fix: spoof the police flag

`VEHICLE::_IS_LAW_ENFORCEMENT_VEHICLE`: hash `0x1A222320871FDED3`, handler RVA `0x04A89010`, impl RVA `0x04AA8490`.

1. Diagnostic plugin: hook the handler (and the impl, which engine code may call directly) and log every call while the player presses Register at Moses and enters a mod shop.
2. If the registration or the shop asks there: answer `false` for the player's vehicle only, near Moses / in a shop.
3. If they don't ask through it, find where the preset's police trait is read instead.

## Other notes

- Registered cars carry decorator `0x8966D371` set to their setup/preset; Scooter Bros sets it on delivery (found by Real Garages VI).
- **Don't call vehicle natives during loading.** `AVURKeyless.asi` (another mod) called `GET_CLOSEST_VEHICLE` every frame, faulted inside it while the game was loading (access violation reading `0x8`), and the game froze on a black screen at every launch. Vehicle natives take the game's vehicle script lock; a fault inside one leaves it held.
- Mod item slots (1.0.2.1): `CHASSIS 0xD418625E`, `UTILITY 0xDAF5042E`, `PROPSET_EXTERIOR 0x232D2B5F`, `PROPSET_INTERIOR 0xAC89920D`, `INTERIOR_PROPSET 0x9E7C10CF`, `INTERIOR 0x216993EA`, `INTERIOR_ACCESSORIES 0xD628C6AD`, `CARGO 0xF225A922`, `ROOF 0xBC96A7E5`, `CONVERTIBLE_ROOF 0xA67FA144`, `BOOST 0xCF237743`, `TRACKER 0x8C570222`, `PAINT1..3 0xFDB508CB / 0x96853611 / 0x5A3D8325`. The police lightbar and decals are in none of these: still to find.
