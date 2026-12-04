-- flash.lua - the M29F160 flash of the cartridge on MAME (MAME's gameboy driver has an MBC3 with ROM only).
-- The writes of the CPU to 0x0000-0x7FFF are watched for the AMD command cycles (flash.s): unlock 0xAA at xAAA,
-- 0x55 at x555 (the low 12 bits of the address), then 0xA0 + one byte = program (bits only go 1 -> 0), or 0x80,
-- 0xAA, 0x55, 0x30 = erase the 64KB sector, or 0xF0 = reset. The flash address is the ROM bank written to
-- 0x2000-0x3FFF times 16KB + the offset in the window (0x4000-0x7FFF). The work is done at once on the ROM region,
-- so the polling of DQ7 sees the data (or 0xFF) right away.
-- TZ_FLASH_OUT set: the ROM is written to that file when MAME stops (the next run boots with the changes).
-- Loaded by run.lua with dofile(), or given to MAME as the autoboot script (run.py without --headless).
local sp = manager.machine.devices[":maincpu"].spaces["program"]
local rom = manager.machine.memory.regions[":cartslot:rom"]
local bank, st = 1, 0

local function faddr(a)
  if a < 0x4000 then return a end
  return (bank * 0x4000 + (a - 0x4000)) % rom.size
end

flash_tap = sp:install_write_tap(0x0000, 0x7FFF, "flash", function(offset, data, mask)
  local a = offset
  local v = data & 0xFF
  if a >= 0x2000 and a < 0x4000 then
    bank = v & 0x7F
    if bank == 0 then bank = 1 end
    return
  end
  if a < 0x4000 then return end
  local lo = a & 0xFFF
  if v == 0xF0 and (st == 0 or st == 1 or st == 2 or st == 4 or st == 5) then st = 0 return end
  if st == 0 then st = (lo == 0xAAA and v == 0xAA) and 1 or 0
  elseif st == 1 then st = (lo == 0x555 and v == 0x55) and 2 or 0
  elseif st == 2 then
    if lo == 0xAAA and v == 0xA0 then st = 3
    elseif lo == 0xAAA and v == 0x80 then st = 4
    else st = 0 end
  elseif st == 3 then                                   -- program one byte
    local fa = faddr(a)
    rom:write_u8(fa, rom:read_u8(fa) & v)
    st = 0
  elseif st == 4 then st = (lo == 0xAAA and v == 0xAA) and 5 or 0
  elseif st == 5 then st = (lo == 0x555 and v == 0x55) and 6 or 0
  elseif st == 6 then
    if v == 0x30 then                                   -- erase the 64KB sector
      local base = faddr(a) & ~0xFFFF
      for k = 0, 0xFFFF do rom:write_u8(base + k, 0xFF) end
    end
    st = 0
  end
end)

local function save()
  local out = os.getenv("TZ_FLASH_OUT")
  if out and out ~= "" then
    local f = io.open(out, "wb")
    local t = {}
    for k = 0, rom.size - 1, 4096 do
      local c = {}
      for j = 0, 4095 do c[#c + 1] = string.char(rom:read_u8(k + j)) end
      t[#t + 1] = table.concat(c)
    end
    f:write(table.concat(t))
    f:close()
  end
end

flash_stop = emu.add_machine_stop_notifier(save)   -- global: kept from the GC
