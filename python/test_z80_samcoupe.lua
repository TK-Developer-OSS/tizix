-- test_z80_samcoupe.lua - MAME autoboot script for python/test_z80_samcoupe.py (SAM Coupe).
-- Waits for the tizix prompt, then types each line of the file named by TZ_LINES, waiting for the prompt after each,
-- and prints the screen (hi.s's text shadow at 0xF400, 64 x 24) between "@@SCREEN <n>" and "@@END" lines.
-- The keys are pressed directly on the key lines (MAME's natural keyboard has no | for the SAM): TZ_KEYS names a file of
-- "<char code> <line> <mask> <modifier line> <modifier mask>" rows (modifier line -1 = none), made by the .py from keys.inc.
-- TZ_SNAP set: a PNG snapshot at the end.  Exits MAME when done or after TZ_TIMEOUT frames.
local lines, keys = {}, {}
for l in io.lines(os.getenv("TZ_LINES")) do lines[#lines + 1] = l end
for l in io.lines(os.getenv("TZ_KEYS")) do
  local c, ln, m, ml, mm = l:match("(%d+) (%d+) (%d+) (%-?%d+) (%d+)")
  keys[tonumber(c)] = { tonumber(ln), tonumber(m), tonumber(ml), tonumber(mm) }
end
local limit = tonumber(os.getenv("TZ_TIMEOUT") or "30000")
local sp = manager.machine.devices[":maincpu"].spaces["program"]
local ports = manager.machine.ioport.ports
local f, state, idx, since = 0, "boot", 0, 0
local steps, step = {}, 0      -- {field, value, frames}

local function field(line, mask) return ports[":kbd_" .. line]:field(mask) end

local function post(s)
  for i = 1, #s do
    local k = keys[s:byte(i)]
    if k then
      local key = field(k[1], k[2])
      local mod = k[3] >= 0 and field(k[3], k[4]) or nil
      if mod then steps[#steps + 1] = { mod, 1, 2 } end
      steps[#steps + 1] = { key, 1, 3 }
      steps[#steps + 1] = { key, 0, 2 }
      if mod then steps[#steps + 1] = { mod, 0, 2 } end
    end
  end
end

local function screen()
  local rows = {}
  for r = 0, 23 do
    local t = {}
    for c = 0, 63 do
      local b = sp:read_u8(0xF400 + r * 64 + c)
      if b < 32 or b > 126 then b = 46 end
      t[#t + 1] = string.char(b)
    end
    rows[#rows + 1] = (table.concat(t):gsub("%s+$", ""))
  end
  return (table.concat(rows, "\n"):gsub("%s+$", ""))
end

local function prompt() return screen():sub(-2) == "]#" end

local function dump(n)
  print("@@SCREEN " .. n)
  print(screen())
  print("@@END")
end

emu.register_frame_done(function()
  f = f + 1
  since = since + 1
  if f > limit then dump("timeout") manager.machine:exit() return end
  -- the key presses, one step at a time
  if #steps > 0 then
    if step == 0 then steps[1][1]:set_value(steps[1][2]) step = steps[1][3] end
    step = step - 1
    if step == 0 then table.remove(steps, 1) end
    since = 0
    return
  end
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
        post(lines[idx] .. "\r")
        since = 0
      end
    end
  elseif state == "done" and since > 5 then
    manager.machine:exit()
  end
end)
