--!nonstrict
-- anything_goes_diag.luau - Anything Goes: vehicle inspector + police preset lab (2026-12-21).
-- Page Down: inspects the vehicle you're in, else the nearest one within 6 m, and writes it all to vise.log
-- ("AnythingGoes diag:" lines). Read-only. No native is called except on a key press.
-- Ctrl + Page Down (lab, Coquette only): see police_look() below.

local KEY = "PAGEDOWN"
local ZERO = string.rep("\0", 16)

local function call(name, sig, ...)
  local r = table.pack(pcall(vise.native.call, name, sig, ...))
  if not r[1] then return nil, tostring(r[2]) end
  return table.unpack(r, 2, r.n)
end
local function valid(h) return type(h) == "string" and #h == 16 and h ~= ZERO end
local function s32(x) if x >= 0x80000000 then return x - 0x100000000 end return x end
local function show(v)
  if v == nil then return "err" end
  if type(v) == "boolean" then return v and "1" or "0" end
  if type(v) == "number" then
    if v > 255 or v < -255 then return string.format("0x%08X", v % 0x100000000) end
    return tostring(v)
  end
  if type(v) == "string" and #v == 16 then return "handle" end
  return tostring(v)
end
local function log(s) vise.log("AnythingGoes diag: " .. s) end
-- Second cell of an entity handle, printed like the probe plugin does, to match their log lines.
local function cells(h)
  local out = {}
  for i = 16, 9, -1 do table.insert(out, string.format("%02X", string.byte(h, i))) end
  return (string.gsub(table.concat(out), "^0+", ""))
end

-- Mod item slots known in 1.0.2.1 (VISE docs, player-swap-and-mods).
local SLOTS = {
  {"CHASSIS", 0xD418625E}, {"UTILITY", 0xDAF5042E}, {"PROPSET_EXTERIOR", 0x232D2B5F},
  {"PROPSET_INTERIOR", 0xAC89920D}, {"INTERIOR_PROPSET", 0x9E7C10CF}, {"INTERIOR", 0x216993EA},
  {"INTERIOR_ACCESSORIES", 0xD628C6AD}, {"CARGO", 0xF225A922}, {"ROOF", 0xBC96A7E5},
  {"CONVERTIBLE_ROOF", 0xA67FA144}, {"BOOST", 0xCF237743}, {"TRACKER", 0x8C570222},
  {"PAINT1", 0xFDB508CB}, {"PAINT2", 0x96853611}, {"PAINT3", 0x5A3D8325},
}
-- Decorators the game sets or reads on registered vehicles (found by Real Garages VI).
local DECORS = {
  {0x05C88851, "bool"}, {0x45EEBD7D, "int"}, {0x8966D371, "int"}, {0xE1F42F54, "int"},
  {0x46AC052A, "none"}, {0xD1A4510E, "none"},
}

local function target()
  local me = call("PLAYER::PLAYER_PED_ID", "->h")
  if not valid(me) then return nil end
  local v = call("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", me, false)
  if valid(v) then return v, "inside" end
  local x, y, z = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", me, true)
  if not x then return nil end
  for _, flags in ipairs({0, 70}) do
    v = call("VEHICLE::GET_CLOSEST_VEHICLE", "v3,f32,u64,i32->h", x, y, z, 6.0, 0, flags)
    if valid(v) and call("ENTITY::DOES_ENTITY_EXIST", "h->b", v) == true then return v, "nearby" end
  end
  return nil
end

local count = 0
local function inspect()
  local v, how = target()
  if not v then
    pcall(vise.subtitle.show, "Anything Goes: no vehicle found (get in or stand next to it)", 3000)
    return
  end
  count += 1
  local label = "#" .. count
  log(string.format("%s ---- vehicle %s (%s), model %s", label, cells(v), how, show(call("ENTITY::GET_ENTITY_MODEL", "h->u64", v))))
  log(string.format("%s pop %s, mission %s, police %s, siren %s, stolen %s, lock %s, predefined %s",
    label, show(call("ENTITY::GET_ENTITY_POPULATION_TYPE", "h->i32", v)),
    show(call("ENTITY::IS_ENTITY_A_MISSION_ENTITY", "h->b", v)),
    show(call("VEHICLE::_IS_LAW_ENFORCEMENT_VEHICLE", "h->b", v)),
    show(call("VEHICLE::IS_VEHICLE_SIREN_ON", "h->b", v)),
    show(call("VEHICLE::IS_VEHICLE_STOLEN", "h->b", v)),
    show(call("VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS", "h->i32", v)),
    show(call("VEHICLE::_GET_PREDEFINED_VEHICLE_HASH", "h,b->i32", v, false))))
  log(string.format("%s inventory %s, linked interaction %s, can have trunk %s, trunk id %s",
    label, show(call("ENTITY::_GET_INVENTORY_HASH_FROM_ENTITY", "h->i32", v)),
    show(call("ENTITY::_GET_LINKED_INTERACTION_HASH_OF_ENTITY", "h->u32", v)),
    show(call("INVENTORY::_INVENTORY_CAN_VEHICLE_HAVE_INVENTORY", "h->b", v)),
    show(call("INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_VEHICLE", "h->i32", v))))
  log(string.format("%s collection item %s, make item %s", label,
    show(call("VEHICLE::_GET_CURRENT_VEHICLE_ITEM", "h->u32", v)),
    show(call("VEHICLE::_GET_VEHICLE_FITTED_MAKE_ITEM", "h->u32", v))))
  local decs = {}
  for _, d in ipairs(DECORS) do
    local has = call("DECORATOR::DECOR_EXIST_ON", "h,i32->b", v, s32(d[1]))
    local val = ""
    if has == true and d[2] == "int" then val = "=" .. show(call("DECORATOR::DECOR_GET_INT", "h,i32->i32", v, s32(d[1]))) end
    if has == true and d[2] == "bool" then val = "=" .. show(call("DECORATOR::DECOR_GET_BOOL", "h,i32->b", v, s32(d[1]))) end
    table.insert(decs, string.format("%08X:%s%s", d[1], show(has), val))
  end
  log(label .. " decorators " .. table.concat(decs, " "))
  local parts = {}
  for _, s in ipairs(SLOTS) do
    local item = call("VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE", "h,u32->u32", v, s[2])
    if type(item) == "number" then
      item = item % 0x100000000
      if item ~= 0 and item ~= 0xFFFFFFFF then table.insert(parts, string.format("%s=%08X", s[1], item)) end
    else
      table.insert(parts, s[1] .. "=err")
    end
  end
  log(label .. " mod items " .. (#parts > 0 and table.concat(parts, " ") or "(none)"))
  pcall(vise.subtitle.show, "Anything Goes: inspection " .. label .. " written to vise.log", 3000)
end

-- Lab (changes the vehicle, not the save): Ctrl + Page Down in a Coquette applies the police Coquette preset
-- (0xA5088879, read off a real police car), then inspects again one second later.
local COQUETTE = "0x96F79E5E3405B7E9"
local POLICE_SETUP = 0xA5088879
local tries = 0
local function police_look()
  local me = call("PLAYER::PLAYER_PED_ID", "->h")
  local v = valid(me) and call("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", me, false) or nil
  if not valid(v) then
    pcall(vise.subtitle.show, "Anything Goes lab: get in the Coquette first", 3000)
    return
  end
  local model = call("ENTITY::GET_ENTITY_MODEL", "h->u64", v)
  if type(model) ~= "string" or string.upper(model) ~= string.upper(COQUETTE) then
    pcall(vise.subtitle.show, "Anything Goes lab: not a Coquette, nothing done", 3000)
    log("lab: refused, model " .. tostring(model))
    return
  end
  tries += 1
  -- Applies the police preset (A5088879, checked in the preset catalogue), keeps the vehicle's own paint and
  -- removes the tracker item the preset adds back.
  local make = call("VEHICLE::_GET_VEHICLE_PRESET_MAKE_ITEM", "u32->u32", POLICE_SETUP)
  if not (type(make) == "number" and make ~= 0 and make % 0x100000000 ~= 0xFFFFFFFF) then
    log("lab: A5088879 is not in the preset catalogue, nothing done")
    return
  end
  local PAINTS = {0xFDB508CB, 0x96853611, 0x5A3D8325}
  local saved = {}
  for i, slot in ipairs(PAINTS) do
    local item = call("VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE", "h,u32->u32", v, slot)
    if type(item) == "number" then item = item % 0x100000000 end
    if type(item) == "number" and item ~= 0 and item ~= 0xFFFFFFFF then saved[i] = item end
  end
  call("VEHICLE::_APPLY_VEHICLE_PRESET_BY_HASH", "h,u32->", v, POLICE_SETUP)
  vise.wait(250)
  local tracker = call("VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE", "h,u32->u32", v, 0x8C570222)
  if type(tracker) == "number" then tracker = tracker % 0x100000000 end
  if type(tracker) == "number" and tracker ~= 0 and tracker ~= 0xFFFFFFFF then
    call("VEHICLE::_REMOVE_MOD_ITEM_FROM_VEHICLE", "h,u32->", v, tracker)
  end
  local restored = 0
  for i = 1, 3 do
    if saved[i] then
      call("VEHICLE::_ADD_MOD_ITEM_TO_VEHICLE", "h,u32,b->", v, saved[i], false)
      restored += 1
    end
  end
  log(string.format("lab: police preset applied, tracker %s removed, %d original paint item(s) put back",
    show(tracker), restored))
  pcall(vise.subtitle.show, "Anything Goes lab: done, inspecting in 1 s", 3000)
  vise.wait(1000)
  inspect()
end

-- Shift + Page Down: gets the vehicle you're in ready for Moses, like "All Vehicle Unlock & Register" did.
-- Takes the tracker off (Moses' gate stays shut for an advanced one), marks it stolen and not the player's, and
-- lets it be resprayed. Refused on a vehicle the game knows as registered (decorator 0x05C88851).
local function sprayable(v) return show(call("0x72A056E47F0055EC", "h->b", v)) end -- IS_VEHICLE_SPRAYABLE
local function make_ready()
  local me = call("PLAYER::PLAYER_PED_ID", "->h")
  local v = valid(me) and call("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", me, false) or nil
  if not valid(v) then
    pcall(vise.subtitle.show, "Anything Goes: get in the vehicle first", 3000)
    return
  end
  if call("DECORATOR::DECOR_GET_BOOL", "h,i32->b", v, 0x05C88851) == true then
    log("ready: refused, this vehicle is already registered")
    pcall(vise.subtitle.show, "Anything Goes: already registered, nothing done", 3000)
    return
  end
  local item = call("VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE", "h,u32->u32", v, 0x8C570222)
  if type(item) == "number" then item = item % 0x100000000 end
  local had = type(item) == "number" and item ~= 0 and item ~= 0xFFFFFFFF
  if had then call("VEHICLE::_REMOVE_MOD_ITEM_FROM_VEHICLE", "h,u32->", v, item) end
  local stolen, spray = show(call("VEHICLE::IS_VEHICLE_STOLEN", "h->b", v)), sprayable(v)
  call("VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER", "h,b->", v, false)
  call("VEHICLE::SET_VEHICLE_IS_STOLEN", "h,b->", v, true)
  call("0x83EC5DAEB55542D8", "h,b->", v, true) -- SET_CAN_RESPRAY_VEHICLE
  vise.wait(250)
  log(string.format("ready: vehicle %s, tracker %s, stolen %s -> %s, can be resprayed %s -> %s", cells(v),
    had and string.format("%08X taken off", item) or "none", stolen,
    show(call("VEHICLE::IS_VEHICLE_STOLEN", "h->b", v)), spray, sprayable(v)))
  pcall(vise.subtitle.show, "Anything Goes: vehicle ready for Moses", 3000)
end

log("ready: Page Down inspects the vehicle (read-only), Ctrl + Page Down = police preset lab, Shift + Page Down = get ready for Moses")
vise.on_tick(function()
  if vise.input.just_pressed(KEY) then
    local fn = inspect
    if vise.input.is_down("CTRL") then fn = police_look elseif vise.input.is_down("SHIFT") then fn = make_ready end
    local ok, err = pcall(fn)
    if not ok then log("error: " .. tostring(err)) end
  end
end)
