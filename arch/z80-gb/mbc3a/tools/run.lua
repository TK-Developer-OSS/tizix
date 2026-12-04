-- run.lua - MAME autoboot script for tools/run.py (tizix on MAME's gameboy driver, no window).
-- Plays the actions of the file TZ_ACTS, one per line:
--   press KEY   KEY held 3 frames, then 3 frames up (up down left right a b start select)
--   wait N      N frames
--   prompt      until a prompt with nothing after it is on the screen (at least 10 frames, at most 3000); with
--               TZ_TRACE, until the console's output ends with the prompt (the screen is not read meanwhile: on MAME,
--               reading the LCD registers or VRAM from Lua while the program runs can hang the emulation)
-- then prints between "@@BEGIN" and "@@END": the transcript (TZ_TRACE = the address of console.c con_trace, every
-- write to it is a character given to the console), the screen as text (window rows marked "|", the arrow as
-- "▶", other tiles that are not text as "#"), and the memory of TZ_PEEK ("ADDR:LEN ..."). TZ_SNAP set: a PNG.
dofile(os.getenv("TZ_TOOLS") .. "/flash.lua")   -- the cartridge flash (writes, erases)
local acts = {}
for l in io.lines(os.getenv("TZ_ACTS")) do acts[#acts + 1] = l end
local sp = manager.machine.devices[":maincpu"].spaces["program"]
local port = manager.machine.ioport.ports[":INPUTS"]
local FIELD = { up = "Up", down = "Down", left = "Left", right = "Right", a = "Button A", b = "Button B",
                start = "Start", select = "Select" }
local log = {}
local tail = ""                                   -- the last characters given to the console
local trace = tonumber(os.getenv("TZ_TRACE") or "")
if trace then
  tap = sp:install_write_tap(trace, trace, "trace", function(offset, data, mask)   -- global: kept from the GC
    local c = string.char(data & 0xFF)
    log[#log + 1] = c
    tail = (tail .. c):sub(-16)
  end)
end

local function row_text(base)
  local t = {}
  for c = 0, 19 do
    local b = sp:read_u8(base + c)
    if b == 0x7F then t[#t + 1] = "\u{25B6}"
    elseif b < 32 or b > 126 then t[#t + 1] = "#"
    else t[#t + 1] = string.char(b) end
  end
  return table.concat(t)
end

local function screen()
  local scy = sp:read_u8(0xFF42) // 8
  local wy = 18
  if sp:read_u8(0xFF40) & 0x20 ~= 0 then wy = sp:read_u8(0xFF4A) // 8 end
  local rows = {}
  for r = 0, 17 do
    if r >= wy then rows[#rows + 1] = "|" .. row_text(0x9C00 + (r - wy) * 32)
    else rows[#rows + 1] = " " .. row_text(0x9800 + ((scy + r) % 32) * 32) end
  end
  return rows
end

local function prompt()
  if trace then return tail:match("%[/root%]# $") ~= nil end
  for _, r in ipairs(screen()) do
    if r:sub(2, 10) == "[/root]# " and r:sub(11):match("^%s*$") then return true end
  end
  return false
end

local i, n, step, f = 1, 0, 0, 0
local function finish()
  print("@@BEGIN")
  if trace then
    print((table.concat(log):gsub("\r", "")))
    print("=== screen ===")
  end
  print(table.concat(screen(), "\n"))
  for pk in (os.getenv("TZ_PEEK") or ""):gmatch("%S+") do
    local ad, ln = pk:match("([^:]+):(%d+)")
    ad = tonumber(ad)
    local t = {}
    for k = 0, tonumber(ln) - 1 do t[#t + 1] = string.format("%02X", sp:read_u8(ad + k)) end
    print(string.format("%04X: %s", ad, table.concat(t, " ")))
  end
  print("@@END")
  if os.getenv("TZ_SNAP") ~= "" then manager.machine.video:snapshot() end
  manager.machine:exit()
end

-- VRAM reads 0xFF while the LCD draws a line (STAT mode 3): read the screen only outside it
local function vram_open()
  return sp:read_u8(0xFF41) & 3 ~= 3
end

emu.register_frame_done(function()
  f = f + 1
  if i > #acts then
    step = step + 1
    if vram_open() or step > 60 then finish() i = i + 1 end
    return
  end
  if i > #acts + 1 then return end
  local cmd, arg = acts[i]:match("^(%S+)%s*(%S*)")
  step = step + 1
  if cmd == "wait" then
    if step >= tonumber(arg) then i, step = i + 1, 0 end
  elseif cmd == "press" then
    local fld = port.fields[FIELD[arg]]
    if step == 1 then fld:set_value(1) elseif step == 4 then fld:clear_value() end
    if step >= 6 then i, step = i + 1, 0 end
  elseif cmd == "prompt" then
    if (step >= 10 and step % 5 == 0 and (trace or vram_open()) and prompt()) or step >= 3000 then i, step = i + 1, 0 end
  else
    i, step = i + 1, 0
  end
end)
