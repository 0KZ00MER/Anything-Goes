--!nonstrict
-- anything_goes_diag.luau - Anything Goes: inspection d'un vehicule + labo preset police (2026-12-21).
-- Page Down : la voiture dans laquelle tu es, sinon la plus proche a moins de 6 m. Ecrit tout dans vise.log
-- (lignes "diag:"). Ne modifie rien, n'appelle aucune native en dehors d'un appui sur Page Down.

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
local function log(s) vise.log("diag: " .. s) end

-- Emplacements de pieces connus en 1.0.2.1 (docs VISE player-swap-and-mods).
local SLOTS = {
  {"CHASSIS", 0xD418625E}, {"UTILITY", 0xDAF5042E}, {"PROPSET_EXTERIOR", 0x232D2B5F},
  {"PROPSET_INTERIOR", 0xAC89920D}, {"INTERIOR_PROPSET", 0x9E7C10CF}, {"INTERIOR", 0x216993EA},
  {"INTERIOR_ACCESSORIES", 0xD628C6AD}, {"CARGO", 0xF225A922}, {"ROOF", 0xBC96A7E5},
  {"CONVERTIBLE_ROOF", 0xA67FA144}, {"BOOST", 0xCF237743}, {"TRACKER", 0x8C570222},
  {"PAINT1", 0xFDB508CB}, {"PAINT2", 0x96853611}, {"PAINT3", 0x5A3D8325},
}
-- Marqueurs (decorators) que le jeu pose ou lit sur les vehicules enregistres (releves par Real Garages).
local DECORS = {
  {0x05C88851, "bool"}, {0x45EEBD7D, "int"}, {0x8966D371, "int"}, {0xE1F42F54, "int"},
  {0x46AC052A, "none"}, {0xD1A4510E, "none"},
}

local function target()
  local me = call("PLAYER::PLAYER_PED_ID", "->h")
  if not valid(me) then return nil end
  local v = call("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", me, false)
  if valid(v) then return v, "dedans" end
  local x, y, z = call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", me, true)
  if not x then return nil end
  for _, flags in ipairs({0, 70}) do
    v = call("VEHICLE::GET_CLOSEST_VEHICLE", "v3,f32,u64,i32->h", x, y, z, 6.0, 0, flags)
    if valid(v) and call("ENTITY::DOES_ENTITY_EXIST", "h->b", v) == true then return v, "a cote" end
  end
  return nil
end

local count = 0
local function inspect()
  local v, how = target()
  if not v then
    pcall(vise.subtitle.show, "Diag : aucun vehicule (monte dedans ou colle-toi a lui)", 3000)
    return
  end
  count += 1
  local label = "#" .. count
  log(string.format("%s ---- vehicule %s, modele %s", label, how, show(call("ENTITY::GET_ENTITY_MODEL", "h->u64", v))))
  log(string.format("%s pop %s, mission %s, police %s, sirene %s, vole %s, verrou %s, predefini %s",
    label, show(call("ENTITY::GET_ENTITY_POPULATION_TYPE", "h->i32", v)),
    show(call("ENTITY::IS_ENTITY_A_MISSION_ENTITY", "h->b", v)),
    show(call("VEHICLE::_IS_LAW_ENFORCEMENT_VEHICLE", "h->b", v)),
    show(call("VEHICLE::IS_VEHICLE_SIREN_ON", "h->b", v)),
    show(call("VEHICLE::IS_VEHICLE_STOLEN", "h->b", v)),
    show(call("VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS", "h->i32", v)),
    show(call("VEHICLE::_GET_PREDEFINED_VEHICLE_HASH", "h,b->i32", v, false))))
  log(string.format("%s inventaire %s, interaction liee %s, coffre possible %s, id coffre %s",
    label, show(call("ENTITY::_GET_INVENTORY_HASH_FROM_ENTITY", "h->i32", v)),
    show(call("ENTITY::_GET_LINKED_INTERACTION_HASH_OF_ENTITY", "h->u32", v)),
    show(call("INVENTORY::_INVENTORY_CAN_VEHICLE_HAVE_INVENTORY", "h->b", v)),
    show(call("INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_VEHICLE", "h->i32", v))))
  local decs = {}
  for _, d in ipairs(DECORS) do
    local has = call("DECORATOR::DECOR_EXIST_ON", "h,i32->b", v, s32(d[1]))
    local val = ""
    if has == true and d[2] == "int" then val = "=" .. show(call("DECORATOR::DECOR_GET_INT", "h,i32->i32", v, s32(d[1]))) end
    if has == true and d[2] == "bool" then val = "=" .. show(call("DECORATOR::DECOR_GET_BOOL", "h,i32->b", v, s32(d[1]))) end
    table.insert(decs, string.format("%08X:%s%s", d[1], show(has), val))
  end
  log(label .. " marqueurs " .. table.concat(decs, " "))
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
  log(label .. " pieces " .. (#parts > 0 and table.concat(parts, " ") or "(aucune)"))
  pcall(vise.subtitle.show, "Diag " .. label .. " ecrit dans vise.log", 3000)
end

-- Labo (change la voiture, pas la sauvegarde) : Ctrl + Page Down dans une Coquette pose le setup de la Coquette
-- de police (0xA5088879, lu sur une vraie voiture de police), puis refait l'inspection une seconde plus tard.
local COQUETTE = "0x96F79E5E3405B7E9"
local POLICE_SETUP = 0xA5088879
local tries = 0
local function police_look()
  local me = call("PLAYER::PLAYER_PED_ID", "->h")
  local v = valid(me) and call("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", me, false) or nil
  if not valid(v) then
    pcall(vise.subtitle.show, "Labo : monte d'abord dans la Coquette", 3000)
    return
  end
  local model = call("ENTITY::GET_ENTITY_MODEL", "h->u64", v)
  if type(model) ~= "string" or string.upper(model) ~= string.upper(COQUETTE) then
    pcall(vise.subtitle.show, "Labo : ce n'est pas une Coquette, rien fait", 3000)
    log("labo : refuse, modele " .. tostring(model))
    return
  end
  tries += 1
  -- Pose le preset police (A5088879, verifie dans le catalogue), en gardant les peintures d'origine de la voiture
  -- et en retirant le traceur que le preset remet.
  local make = call("VEHICLE::_GET_VEHICLE_PRESET_MAKE_ITEM", "u32->u32", POLICE_SETUP)
  if not (type(make) == "number" and make ~= 0 and make % 0x100000000 ~= 0xFFFFFFFF) then
    log("labo : A5088879 absent du catalogue des presets, rien fait")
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
  log(string.format("labo : preset police pose, traceur %s retire, %d peinture(s) d'origine remise(s)",
    show(tracker), restored))
  pcall(vise.subtitle.show, "Labo : fait, inspection dans 1 s", 3000)
  vise.wait(1000)
  inspect()
end

log("pret : Page Down inspecte le vehicule (lecture seule), Ctrl + Page Down = labo setup police")
vise.on_tick(function()
  if vise.input.just_pressed(KEY) then
    local lab = vise.input.is_down("CTRL")
    local ok, err = pcall(lab and police_look or inspect)
    if not ok then log("erreur : " .. tostring(err)) end
  end
end)
