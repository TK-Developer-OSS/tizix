-- test_z80_sharpmz.lua - MAME autoboot script for python/test_z80_sharpmz.py (Sharp MZ-700, tape).
-- Presses PLAY, then plays the parts MAME does not emulate: the tape motor (on/off as the kernel wants it, from 0xF3F0)
-- and the user who rewinds the tape when the kernel shows REWIND (0xF3F1 = 0xA1: seek to MZ_TFS, the start of the
-- volume part).  Waits for the tizix prompt, then types each line of the file named by TZ_LINES, waiting for the
-- prompt after each, and prints the screen (the kernel's ASCII shadow at 0xF400, 40 x 25) between "@@SCREEN <n>" and
-- "@@END".  0xE000-0xFFFF is read through MAME's bank device: the CPU's own view is the I/O whenever the kernel has it
-- mapped in, which is most of the time while the tape is read.  TZ_SNAP set: a PNG snapshot at the end.
-- Exits MAME when done or after TZ_TIMEOUT frames.
local lines = {}
for l in io.lines(os.getenv("TZ_LINES")) do lines[#lines + 1] = l end
local limit = tonumber(os.getenv("TZ_TIMEOUT") or "300000")
local tfs = tonumber(os.getenv("MZ_TFS"))
local cas
for _, c in pairs(manager.machine.cassettes) do cas = c end
local bk = manager.machine.devices[":banke"].spaces["program"]
local function rd(a) return bk:read_u8(a - 0xE000) end
local kb = manager.machine.natkeyboard
local f, state, idx, since, rewinds = 0, "boot", 0, 0, 0

local function screen()
  local rows = {}
  for r = 0, 24 do
    local t = {}
    for c = 0, 39 do
      local b = rd(0xF400 + r * 40 + c)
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
  if f == 2 then cas:play() end
  if f > 2 then cas.motor_state = rd(0xF3F0) ~= 0xA0 end
  if rd(0xF3F1) == 0xA1 then
    bk:write_u8(0xF3F1 - 0xE000, 0)
    cas:seek(tfs, "set")
    cas:play()                          -- at the very end MAME stops the tape: PLAY again, as the user would
    rewinds = rewinds + 1
  end
  if f > limit then print("@@REWINDS " .. rewinds .. " FRAME " .. f) dump("timeout") manager.machine:exit() return end
  if state == "boot" then
    state = "wait" since = 0
  elseif state == "wait" then
    if not kb.is_posting and since > 25 and f % 10 == 0 and prompt() and rd(0xF3F0) ~= 0xA1 then
      print("@@REWINDS " .. rewinds .. " FRAME " .. f)
      dump(idx)
      idx = idx + 1
      if idx > #lines then
        if os.getenv("TZ_SNAP") then manager.machine.video:snapshot() end
        state = "done"
        since = 0
      else
        kb:post(lines[idx] .. "\n")
        since = 0
      end
    end
  elseif state == "done" and since > 5 then
    manager.machine:exit()
  end
end)
