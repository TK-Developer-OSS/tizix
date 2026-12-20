-- test_z80_pc6001.lua - MAME autoboot script for python/test_z80_pc6001.py (NEC PC-6001mkII, tape).
-- Waits for the tizix prompt, then types each line of the file named by TZ_LINES, waiting for the prompt after each,
-- and prints the screen (N60 text VRAM at 0xE200, 32 x 16, ASCII) between "@@SCREEN <n>" and "@@END".
-- MAME's PC-6001 keyboard has no natural-keyboard lower case and no | > < { }: the keys are pressed one by one here
-- (SHIFT + letter = lower case; F1-F5 = | > < { }, as arch/z80-pc6001/mk2/console.c maps them).
-- The tape needs nothing: MAME's sub CPU plays, stops and rewinds it as the kernel asks.  TZ_SNAP set: a PNG snapshot
-- at the end.  Exits MAME when done or after TZ_TIMEOUT frames.
local lines = {}
for l in io.lines(os.getenv("TZ_LINES")) do lines[#lines + 1] = l end
local limit = tonumber(os.getenv("TZ_TIMEOUT") or "1500000")
local sp = manager.machine.devices[":maincpu"].spaces["program"]
local ports = manager.machine.ioport.ports
local f, state, idx, since = 0, "boot", 0, 0
local queue, qstep, cur = {}, 0, nil

-- a character -> { port, mask, shift }
local function key(c)
  local b = string.byte(c)
  if c == "\n" then return { ":key1", 0x2000, false } end
  if b >= 0x61 and b <= 0x7A then return { ":key3", 1 << (b - 0x60), true } end
  if b >= 0x40 and b <= 0x5F then return { ":key3", 1 << (b - 0x40), false } end
  if b >= 0x20 and b <= 0x3F then
    local sh = { ["!"] = "1", ["\""] = "2", ["#"] = "3", ["$"] = "4", ["%"] = "5", ["&"] = "6", ["'"] = "7",
                 ["("] = "8", [")"] = "9", ["="] = "0", [";"] = ",", [":"] = ".", ["?"] = "/" }
    if sh[c] then return { ":key2", 1 << (string.byte(sh[c]) - 0x20), true } end
    return { ":key2", 1 << (b - 0x20), false }
  end
  local fk = { ["|"] = { 1, false }, [">"] = { 2, false }, ["<"] = { 4, false }, ["{"] = { 8, false },
               ["}"] = { 16, false }, ["\\"] = { 1, true }, ["~"] = { 2, true }, ["`"] = { 4, true } }
  if fk[c] then return { ":key_fn", fk[c][1], fk[c][2] } end
  return nil
end

local function set(k, v)
  if k[3] then ports[":key_modifiers"]:field(0x02):set_value(v) end
  ports[k[1]]:field(k[2]):set_value(v)
end

local function screen()
  local rows = {}
  for r = 0, 15 do
    local t = {}
    for c = 0, 31 do
      local b = sp:read_u8(0xE200 + r * 32 + c)
      if b < 32 or b > 126 then b = 46 end
      t[#t + 1] = string.char(b)
    end
    rows[#rows + 1] = (table.concat(t):gsub("%s+$", ""))
  end
  return (table.concat(rows, "\n"):gsub("%s+$", ""))
end

local function prompt() return screen():sub(-2) == "]#" end

local function dump(n)
  print("@@FRAME " .. f)
  print("@@SCREEN " .. n)
  print(screen())
  print("@@END")
end

-- one key: 4 frames down, 4 up (the sub CPU looks at the keys 250 times a second)
local function typing()
  if not cur then
    if #queue == 0 then return false end
    cur = table.remove(queue, 1)
    qstep = 0
  end
  qstep = qstep + 1
  if qstep == 1 then set(cur, 1)
  elseif qstep == 5 then set(cur, 0)
  elseif qstep == 9 then cur = nil end
  return true
end

local want, lastw = tonumber(os.getenv("TZ_WANT") or ""), -1   -- the address of diskio.c tape_want: print its changes
emu.register_frame_done(function()
  f = f + 1
  if want then
    local w = sp:read_u16(want)
    if w ~= lastw then print("@@WANT " .. f .. " " .. w) lastw = w end
  end
  since = since + 1
  if f > limit then dump("timeout") manager.machine:exit() return end
  if typing() then since = 0 return end
  if state == "boot" then
    state = "wait" since = 0
  elseif state == "wait" then
    if since > 25 and f % 10 == 0 and prompt() then
      dump(idx)
      idx = idx + 1
      if idx > #lines then
        if os.getenv("TZ_SNAP") then manager.machine.video:snapshot() end
        state = "done"
        since = 0
      else
        for c in (lines[idx] .. "\n"):gmatch(".") do
          local k = key(c)
          if k then queue[#queue + 1] = k end
        end
        since = 0
      end
    end
  elseif state == "done" and since > 5 then
    manager.machine:exit()
  end
end)
