--!nonstrict
-- anything_goes.luau - Anything Goes: Page Down gets the vehicle you're in ready for Moses' garage.
-- Works with plugins/anything_goes.asi, which listens to the same key: the plugin makes the game take this one
-- vehicle for its civilian version, this script takes the tracker off, marks it stolen and tells you what to do next.
-- No native is called except on a key press.

local KEY = "PAGEDOWN"
local ZERO = string.rep("\0", 16)
local TRACKER, REGISTERED = 0x8C570222, 0x05C88851

-- item = {item to answer with, name}; false = can't be kept yet
-- (same list as plugin/vehicles.h)
local LOCKED = {
  [0xF2ECAA9D] = {0x8FC5D841, "'07 Bravado Buffalo"},
  [0xD5B0C1FB] = {0xE61A7EEB, "'19 Bravado Buffalo"},
  [0xD64503B7] = {0x55A7A961, "'95 Bravado Bison 900"},
  [0x07EF3140] = {0xB662C1F3, "'98 Declasse Burrito"},
  [0x70612BE3] = {0xB15D46FF, "Bravado Bison 1800"},
  [0x672D55BC] = {0x90680C90, "Bravado Gauntlet Hellfire"},
  [0xEFA1BC7E] = {0x1456E9C9, "Declasse Granger"},
  [0x0CC920FF] = {0xAB6613EB, "Dinka Verus"},
  [0xFA0FA8ED] = {0x31976EFF, "Dundreary Landstalker XL"},
  [0x40AAA8F5] = {0xC5D61E8B, "Invetero Coquette D10"},
  [0x4990D39E] = {0x49A3D05B, "Mer-Can Blast"},
  [0xBADBDC96] = {0xC26DB349, "Pegassi Tempesta"},
  [0x186742C0] = {0xDA5C6966, "Vapid Aleutian"},
  [0x5542604E] = {0xA547B790, "Vapid Lowline"},
  [0x3EB95635] = {0x9B6022CF, "Vapid Montagne"},
  [0xE94C8542] = {0x4F76927A, "Vapid Stanier G2"},
  [0x685CBD1E] = {0x6C8CF20D, "Western Sovereign 107"},
  [0x4AA3E1C7] = {false, "'92 Mammoth Patriot"},
  [0x9E5792E8] = {false, "'99 Interstate Stockade"},
  [0x015A4C8B] = {false, "Airgator Airboat 09"},
  [0x9A153EB0] = {false, "Brute Police Riot"},
  [0x0F10E079] = {false, "Buckingham Police Maverick"},
  [0xAA075CF9] = {false, "Decker Crake"},
  [0x7E85FC82] = {false, "Dingus Como"},
  [0x6E7BB6C7] = {false, "Dingus Garda"},
  [0x96948428] = {false, "Hauners Brigade"},
  [0x24746B27] = {false, "L35P"},
  [0x713D7D65] = {false, "Rugger Rhode"},
  [0x44D11AD0] = {0x15F4283D, "Karin Allander taxi"},
  [0xD147010D] = {0xFA671EFE, "Karin Vivanite taxi"},
  [0xC9034744] = {0x4F76927A, "Vapid Stanier G2 taxi"},
  [0x9AC32B0F] = {0x1456E9C9, "Declasse Granger taxi"},
  [0x000EFAC4] = {0xAF55A8FB, "Bravado Sojourn taxi"},
}
local CIVILIAN = {}
for _, p in pairs(LOCKED) do
  if p[1] then CIVILIAN[p[1]] = p[2] end
end

local function call(name, sig, ...)
  local ok, r = pcall(vise.native.call, name, sig, ...)
  if not ok then return nil end
  return r
end
local function valid(h) return type(h) == "string" and #h == 16 and h ~= ZERO end
local function log(s) vise.log("AnythingGoes: " .. s) end
local function say(s) pcall(vise.subtitle.show, "Anything Goes: " .. s, 5000) end
local function u32(v) return type(v) == "number" and v % 0x100000000 or 0 end
local function item_of(v) return u32(call("VEHICLE::_GET_CURRENT_VEHICLE_ITEM", "h->u32", v)) end

local function make_ready()
  local me = call("PLAYER::PLAYER_PED_ID", "->h")
  local v = valid(me) and call("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", me, false) or nil
  if not valid(v) then return say("get in the vehicle first") end
  -- The game marks a vehicle as registered even when it went through Moses with a kit the collection can't keep:
  -- white icon on the map, not in Scooter Bros. A kept one is linked by the plugin and answers its civilian item at
  -- once; the other still answers its own item, because the plugin waits 200 ms after the key before marking it.
  local registered = call("DECORATOR::DECOR_GET_BOOL", "h,i32->b", v, REGISTERED) == true
  local before = item_of(v)
  if registered and not LOCKED[before] then
    log(string.format("already registered, item %08X", before))
    return say("this one is already yours")
  end
  vise.wait(500) -- the plugin has marked it by now: a listed vehicle must answer with its other item
  local item = item_of(v)
  local locked = LOCKED[item]
  if locked and not locked[1] then
    log(string.format("%s (%08X) refused, no accepted version", locked[2], item))
    return say(locked[2] .. " can't be kept yet, the game has no version the garage accepts")
  end
  if locked then
    log(string.format("%s still answers its own item %08X, plugin missing or too old", locked[2], item))
    return say("the plugin isn't answering. Restart the game, or remove other mods that unlock Moses' garage")
  end
  if not CIVILIAN[item] then
    log(string.format("not in the list, item %08X", item))
    return say("this vehicle isn't in the list, nothing done")
  end
  local tracker = u32(call("VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE", "h,u32->u32", v, TRACKER))
  if tracker ~= 0 and tracker ~= 0xFFFFFFFF then
    call("VEHICLE::_REMOVE_MOD_ITEM_FROM_VEHICLE", "h,u32->", v, tracker)
  end
  call("VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER", "h,b->", v, false)
  call("VEHICLE::SET_VEHICLE_IS_STOLEN", "h,b->", v, true)
  call("0x83EC5DAEB55542D8", "h,b->", v, true) -- SET_CAN_RESPRAY_VEHICLE
  local name = CIVILIAN[item]
  if registered then
    call("DECORATOR::DECOR_SET_BOOL", "h,i32,b->b", v, REGISTERED, false)
    log(string.format("%s was registered without the mod (item %08X), registered mark now %s", name, before,
      tostring(call("DECORATOR::DECOR_GET_BOOL", "h,i32->b", v, REGISTERED))))
  end
  log(string.format("%s ready, item %08X, model %s, tracker %08X", name, item,
    tostring(call("ENTITY::GET_ENTITY_MODEL", "h->u64", v)), tracker))
  if registered then
    return say(name .. " was registered but not kept. It's ready now, register it again at Moses")
  end
  say(name .. " ready, take it to Moses and register it")
end

log("ready: Page Down = get the vehicle you're in ready for Moses")
vise.on_tick(function()
  if vise.input.just_pressed(KEY) and not vise.input.is_down("CTRL") and not vise.input.is_down("SHIFT") then
    local ok, err = pcall(make_ready)
    if not ok then log("error: " .. tostring(err)) end
  end
end)
