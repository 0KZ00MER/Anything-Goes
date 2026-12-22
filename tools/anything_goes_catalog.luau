--!nonstrict
-- anything_goes_catalog.luau - Anything Goes: one-shot, read-only dump of the game's vehicle items (mod kits).
-- For each one: model, whether the item database knows it, its variant. Written to vise.log, then does nothing.

local BASE = 0 -- to set for each game session: "base=" on the "matched target image" line of vise.log
local DB, KITS = 0x0AB83EC0, 0x0A922F20
local FULL = {[0xC5D61E8B] = true, [0x40AAA8F5] = true, [0xE61A7EEB] = true, [0xD5B0C1FB] = true, [0x808DFE01] = true}

local function log(s) vise.log("AnythingGoes catalog: " .. s) end
local function ptr(at)
  local b = vise.memory.read(at, 8)
  if not b then return nil end
  local p = buffer.readu32(b, 0) + buffer.readu32(b, 4) * 0x100000000
  return p >= 0x10000 and p or nil
end
local function hex(at, n)
  local b = vise.memory.read(at, n)
  if not b then return "unreadable" end
  local out = {}
  for i = 0, n - 4, 4 do out[#out + 1] = string.format("%08X", buffer.readu32(b, i)) end
  return table.concat(out, " ")
end
local function call(name, sig, ...)
  local ok, r = pcall(vise.native.call, name, sig, ...)
  if not ok then return nil end
  return r
end
local function h32(v) return type(v) == "number" and string.format("%08X", v % 0x100000000) or tostring(v) end

local state, db, offsets, count, at, wait_ticks = "start", 0, 0, 0, 0, 0
vise.on_tick(function()
  if state == "done" then return end
  if state == "start" then
    if BASE == 0 then
      log("set BASE first")
      state = "done"
      return
    end
    wait_ticks += 1
    if wait_ticks < 120 then return end
    local me = call("PLAYER::PLAYER_PED_ID", "->h")
    if type(me) ~= "string" or #me ~= 16 or me == string.rep("\0", 16) then return end
    local b, k = ptr(BASE + DB), ptr(BASE + KITS)
    local head = k and vise.memory.read(k, 0x28)
    if not b or not head then
      log("item database not found, nothing done")
      state = "done"
      return
    end
    count = buffer.readu32(head, 0x14)
    offsets = ptr(k + 0x18)
    log(string.format("%d entries, header %s", count, hex(k, 0x28)))
    if not offsets or count == 0 or count > 20000 then
      log("layout not understood, nothing done")
      state = "done"
      return
    end
    db, at, state = b, 0, "walk"
    return
  end
  for _ = 1, 10 do
    if at >= count then
      log("done, " .. count .. " entries read")
      state = "done"
      return
    end
    local o = vise.memory.read(offsets + 4 * at, 4)
    local off = o and buffer.readu32(o, 0) or 0
    at += 1
    local e = off ~= 0 and vise.memory.read(db + off, 0x58) or nil
    if e and buffer.readu8(e, 0x19) == 1 then
      local key = buffer.readu32(e, 0x20)
      local meta = ptr(db + off + 0x10)
      local lists = {}
      local m = meta and vise.memory.read(meta, 0xA0)
      if m then
        -- every {count, capacity, pointer} list of the record; the short ones are written out
        for i = 0x28, 0x90, 0x10 do
          local n, cap = buffer.readu32(m, i), buffer.readu32(m, i + 4)
          local p = buffer.readu32(m, i + 8) + buffer.readu32(m, i + 12) * 0x100000000
          local text = tostring(n)
          if n > 0 and n <= 12 and cap >= n and p > 0x10000 then text ..= "(" .. hex(p, 4 * n) .. ")" end
          lists[#lists + 1] = text
        end
      end
      log(string.format("lists %08X: %s", key, table.concat(lists, " | ")))
    end
  end
end)
