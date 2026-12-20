-- tape.lua - MAME autoboot script for tools/run.sh: the parts of the MZ-700 tape deck MAME does not emulate.
-- Presses PLAY; runs the motor as the kernel wants it (0xF3F0: 0xA0 off, else on); when the kernel asks for a rewind
-- (0xF3F1 = 0xA1, REWIND at the top right) seeks the tape to MZ_TFS (the start of the volume part) and presses PLAY.
-- 0xE000-0xFFFF is read through MAME's bank device (the CPU sees the I/O there while the kernel reads the tape).
local tfs = tonumber(os.getenv("MZ_TFS"))
local cas
for _, c in pairs(manager.machine.cassettes) do cas = c end
local bk = manager.machine.devices[":banke"].spaces["program"]
local f = 0
emu.register_frame_done(function()
  f = f + 1
  if f == 2 then cas:play() end
  if f > 2 then cas.motor_state = bk:read_u8(0xF3F0 - 0xE000) ~= 0xA0 end
  if bk:read_u8(0xF3F1 - 0xE000) == 0xA1 then
    bk:write_u8(0xF3F1 - 0xE000, 0)
    cas:seek(tfs, "set")
    cas:play()
  end
end)
