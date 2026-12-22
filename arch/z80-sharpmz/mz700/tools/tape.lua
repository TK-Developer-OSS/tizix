-- tape.lua - MAME autoboot script for tools/run.sh: the parts of the MZ-700 tape deck MAME does not emulate.
-- Presses PLAY; runs the motor as the kernel wants it (0xF3F0: 0xA0 off, else on); when the kernel asks for a rewind
-- (0xF3F1 = 0xA1, REWIND at the top right) seeks the tape to MZ_TFS (the start of the volume part) and presses PLAY.
-- 0xE000-0xFFFF is read through MAME's bank device (the CPU sees the I/O there while the kernel reads the tape).
-- For hand testing it also turns on the speed display (F11) and turns off the throttle (F10): MAME's own UI keys do
-- not work while the machine has a keyboard.  The host's Backspace and Page Down press the MZ-700's DEL key (MAME's
-- natural keyboard maps only the host's Delete there).
--
-- Fast mode (MZ_MZF and MZ_IMG set, the default of run.sh; task #476): no tape at all, for hand testing.  The kernel
-- (the MZF file's data) is written to its load address and the CPU sent there, as the monitor would after reading it;
-- each call of diskio.c's tape_blk(dst, want) is caught at its first opcode fetch, the sector is copied from the FAT
-- image to dst, HL = want and the opcode fetched is turned into a RET.  The kernel is not changed: the real tape path
-- is what the batch test (python/test_z80_sharpmz.py) checks.
local tfs = tonumber(os.getenv("MZ_TFS"))
local mzfpath, imgpath = os.getenv("MZ_MZF"), os.getenv("MZ_IMG")
local fast = mzfpath and mzfpath ~= "" and imgpath and imgpath ~= ""
local cas
for _, c in pairs(manager.machine.cassettes) do cas = c end
local bk = manager.machine.devices[":banke"].spaces["program"]
local cpu = manager.machine.devices[":maincpu"]
local mem = cpu.spaces["program"]
local f = 0
local inp = manager.machine.input
local bskeys = { inp:code_from_token("KEYCODE_BACKSPACE"), inp:code_from_token("KEYCODE_PGDN") }
local del = manager.machine.ioport.ports[":ROW7"].fields["DEL  HOME"]
local deldown = false

local function slurp(p)
  local h = assert(io.open(p, "rb"))
  local s = h:read("a")
  h:close()
  return s
end

local mzf, img, tblk, tap
if fast then
  mzf, img = slurp(mzfpath), slurp(imgpath)
  -- tape_blk's entry: ld hl,#2 / add hl,sp / ld e,(hl) / inc hl / ld d,(hl) / inc hl / ld (nn),de / ld e,(hl) /
  -- inc hl / ld d,(hl) / ld (nn),de / ld a,i / push af / di
  local sig = "\x21\x02\x00\x39\x5E\x23\x56\x23\xED\x53..\x5E\x23\x56\xED\x53..\xED\x57\xF5\xF3"
  local o = mzf:find(sig, 129)
  assert(o, "tape.lua: tape_blk not found in " .. mzfpath)
  -- the MZF data is loaded at 0x1200; boot.s copies the kernel from 0x1260 (its 0x60-byte stub) to 0x0100
  tblk = (o - 129) - 0x60 + 0x0100
end

local function rd16(a) return mem:read_u8(a) | (mem:read_u8(a + 1) << 8) end

local function hook()
  tap = mem:install_read_tap(tblk, tblk, "tzfast", function(offset, data, mask)
    local pc = cpu.state["PC"].value
    if pc ~= tblk and pc ~= tblk + 1 then return data end     -- a data read, not the opcode fetch
    local sp = cpu.state["SP"].value
    local dst, want = rd16(sp + 2), rd16(sp + 4)
    local base = want * 512
    for i = 0, 511 do
      local b = img:byte(base + i + 1) or 0
      mem:write_u8((dst + i) & 0xFFFF, b)
    end
    cpu.state["HL"].value = want
    return (data & ~0xFF) | 0xC9                                -- RET
  end)
end

emu.register_frame_done(function()
  f = f + 1
  if f == 2 then
    manager.ui.show_fps = true
    manager.machine.video.throttled = false
    if fast then
      local load = mzf:byte(21) | (mzf:byte(22) << 8)
      local exec = mzf:byte(23) | (mzf:byte(24) << 8)
      for i = 129, #mzf do mem:write_u8(load + i - 129, mzf:byte(i)) end
      hook()
      cpu.state["PC"].value = exec
    else
      cas:play()
    end
  end
  local d = inp:code_pressed(bskeys[1]) or inp:code_pressed(bskeys[2])
  if d ~= deldown then
    deldown = d
    if d then del:set_value(1) else del:clear_value() end
  end
  if fast then return end
  if f > 2 then cas.motor_state = bk:read_u8(0xF3F0 - 0xE000) ~= 0xA0 end
  if bk:read_u8(0xF3F1 - 0xE000) == 0xA1 then
    bk:write_u8(0xF3F1 - 0xE000, 0)
    cas:seek(tfs, "set")
    cas:play()
  end
end)
