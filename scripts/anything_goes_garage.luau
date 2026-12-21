--!nonstrict
-- anything_goes_garage.luau - Anything Goes: take registered vehicles out of your collection (2026-12-22).
-- Shift + Delete: lists what the game says you own among the vehicle items known here (read-only, vise.log).
-- Ctrl + Delete, sitting in the vehicle: shows what would be removed. Ctrl + Delete again within 6 seconds
-- removes one of that model from your inventory. The vehicle you sit in stays in the world until you leave it.
-- Nothing is written to the save file by this script: the game writes it the next time it saves.
-- No native is called except on a key press.

local ZERO = string.rep("\0", 16)
local CONFIRM_MS = 6000

-- Collection items. police = the item the police version gives: the collection holds the civilian one.
local MODELS = {
  { name = "Coquette D10", item = 0xC5D61E8B, police = 0x40AAA8F5 },
}
-- Items seen in the game's own vehicle lists, not named yet: only used by the list.
local SEEN = {
  0xFA774D41, 0x69A659DE, 0x2F249BB7, 0xEEC3D166, 0xDC89211E, 0xC337205A, 0xFC517ACC, 0x808DFE01, 0x9D2DE8C5,
  0x8D3F20DC, 0x0BED5956, 0x3A143495, 0x36827158, 0xEE81C4D4, 0x24C93ECE,
}

local function call(name, sig, ...)
  local r = table.pack(pcall(vise.native.call, name, sig, ...))
  if not r[1] then return nil, tostring(r[2]) end
  return table.unpack(r, 2, r.n)
end
local function valid(h) return type(h) == "string" and #h == 16 and h ~= ZERO end
local function s32(x) if x >= 0x80000000 then return x - 0x100000000 end return x end
local function log(s) vise.log("AnythingGoes garage: " .. s) end
local function say(s) pcall(vise.subtitle.show, "Anything Goes: " .. s, 5000) end

local function inventory()
  local me = call("PLAYER::PLAYER_PED_ID", "->h")
  if not valid(me) then return nil end
  local inv = call("INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED", "h->i32", me)
  -- The player's own inventory ids are 0xC0xxxxxx. Anything else is left alone.
  if type(inv) ~= "number" or math.floor((inv % 0x100000000) / 0x1000000) ~= 0xC0 then return nil, inv end
  return inv, me
end

local function owned(inv, item)
  local n = call("INVENTORY::_INVENTORY_GET_ITEM_QUANTITY_WITH_ITEMID", "i32,u32,b->i32", inv, item, true)
  return type(n) == "number" and n or 0
end

local function list()
  local inv = inventory()
  if not inv then return say("no player inventory right now") end
  local total = 0
  for _, m in ipairs(MODELS) do
    local n, p = owned(inv, m.item), owned(inv, m.police)
    log(string.format("list: %s: %d (item %08X), police item %08X: %d", m.name, n, m.item, m.police, p))
    total += n + p
  end
  for _, item in ipairs(SEEN) do
    local n = owned(inv, item)
    if n > 0 then log(string.format("list: item %08X: %d", item, n)) end
    total += n
  end
  log("list: " .. total .. " known vehicle item(s) in all")
  say(total .. " known vehicle(s) in your collection, details in vise.log")
end

local asked = nil -- { item, at }
local function remove()
  local inv, me = inventory()
  if not inv then return say("no player inventory right now") end
  local v = call("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", me, false)
  if not valid(v) then return say("sit in the vehicle you want to remove") end
  local item = call("VEHICLE::_GET_CURRENT_VEHICLE_ITEM", "h->u32", v)
  if type(item) ~= "number" then return say("the game gives no item for this vehicle") end
  item = item % 0x100000000
  if item == 0 or item == 0xFFFFFFFF then return say("the game gives no item for this vehicle") end
  local name, seat_item = string.format("item %08X", item), item
  local n = owned(inv, item)
  for _, m in ipairs(MODELS) do
    if item == m.item or item == m.police then
      name = m.name
      if n == 0 then item = if item == m.police then m.item else m.police; n = owned(inv, item) end
      break
    end
  end
  if n < 1 then
    asked = nil
    log(string.format("remove: %s (seat item %08X) is not in the collection", name, seat_item))
    return say("this vehicle is not in your collection")
  end
  local now = vise.time.clock() * 1000
  if not (asked and asked.item == item and now - asked.at < CONFIRM_MS) then
    asked = { item = item, at = now }
    log(string.format("remove: asked for %s, item %08X, %d owned", name, item, n))
    return say(n == 1 and ("remove your " .. name .. "? Ctrl + Delete again to confirm")
      or string.format("you own %d %s, the game picks which one. Ctrl + Delete again to remove one", n, name))
  end
  asked = nil
  local guid = call("INVENTORY::_INVENTORY_FIND_GUID_FROM_ITEMID", "i32,i32->h", inv, s32(item))
  if not valid(guid) then
    log(string.format("remove: no entry found for item %08X, nothing done", item))
    return say("entry not found, nothing removed")
  end
  local b = buffer.fromstring(guid)
  local result, err = call("INVENTORY::_REMOVE_INVENTORY_ITEM_BY_GUID", "i32,buf->i32", inv, b)
  vise.wait(1000) -- the game's inventory works through a queue
  local after = owned(inv, item)
  log(string.format("remove: %s, item %08X: result %s, owned %d -> %d", name, item, tostring(result or err), n, after))
  say(after < n and string.format("%s removed (%d left)", name, after) or ("the game did not remove the " .. name))
end

log("ready: Shift + Delete lists your known vehicles, Ctrl + Delete (twice) removes the one you're sitting in")
vise.on_tick(function()
  if not vise.input.just_pressed("DELETE") then return end
  local fn = nil
  if vise.input.is_down("CTRL") then fn = remove elseif vise.input.is_down("SHIFT") then fn = list end
  if not fn then return end
  local ok, err = pcall(fn)
  if not ok then log("error: " .. tostring(err)) end
end)
