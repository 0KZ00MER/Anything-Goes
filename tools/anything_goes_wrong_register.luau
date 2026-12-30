--!nonstrict
-- anything_goes_wrong_register.luau - Anything Goes, test only. Ctrl + Page Down takes the tracker off so that the
-- vehicle gets into Moses' garage. With the test plugin (-DAG_TEST), the same keys hide the police tags but not the
-- kit: registering then gives a vehicle that looks registered and isn't kept, to test the repair with Page Down.
local DECORS = {0x05C88851, 0x45EEBD7D, 0x8966D371, 0xE1F42F54, 0x46AC052A}
local function call(name, sig, ...)
  local ok, r = pcall(vise.native.call, name, sig, ...)
  if ok then return r end
  return nil
end
local function s32(x) return x >= 0x80000000 and x - 0x100000000 or x end
vise.on_tick(function()
  if not vise.input.just_pressed("PAGEDOWN") then return end
  local me = call("PLAYER::PLAYER_PED_ID", "->h")
  local v = me and call("PED::GET_VEHICLE_PED_IS_USING", "h,b->h", me, false)
  if type(v) ~= "string" or v == string.rep("\0", 16) then return end
  local out = {}
  for _, d in ipairs(DECORS) do
    out[#out + 1] = string.format("%08X:%s", d, tostring(call("DECORATOR::DECOR_EXIST_ON", "h,i32->b", v, s32(d))))
  end
  vise.log("AnythingGoes test: decorators " .. table.concat(out, " "))
  if not vise.input.is_down("CTRL") then return end
  local t = call("VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE", "h,u32->u32", v, 0x8C570222)
  if type(t) == "number" and t % 0x100000000 ~= 0 and t % 0x100000000 ~= 0xFFFFFFFF then
    call("VEHICLE::_REMOVE_MOD_ITEM_FROM_VEHICLE", "h,u32->", v, t % 0x100000000)
  end
  call("VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER", "h,b->", v, false)
  call("VEHICLE::SET_VEHICLE_IS_STOLEN", "h,b->", v, true)
  call("0x83EC5DAEB55542D8", "h,b->", v, true)
  vise.log("AnythingGoes test: wrong registration armed")
  pcall(vise.subtitle.show, "Anything Goes TEST: register it now, it should NOT be kept", 5000)
end)
