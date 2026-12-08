-- run.lua - MAME autoboot script for tools/run.py (tizix on MAME's nes driver).
-- MAME has no mapper like this cartridge. The image says mapper 3 (CNROM: 32KB PRG, 8KB CHR banks, RAM at
-- 0x6000) and this script does the rest, as the cartridge's own logic does it:
--   write 0x5000 (the latch): bit0-1 = the bank of the RAM at 0x6000, bit2 = MOSI, bit3 = SD /CS, bit4-5 = the
--                CHR bank (passed on to the CNROM register). Every write is one SPI clock.
--   read 0x5000: bit7 = MISO
--   0x6000-0x7FFF: 4 banks of 8KB (kept here; MAME's own 8KB is not used)
--   the SD card: SPI mode, block addresses (SDHC), on the image file TZ_SD
-- With TZ_ACTS (headless): plays the actions of that file, one per line:
--   wait N      N frames
--   until TEXT  until the console's output ends with TEXT (at most 3000 frames, or TZ_UNTIL_MAX)
--   out N       N lines of text straight into the console's ring (TZ_CON = "buf head tail", the addresses in
--               crt0.s), as fast as the ring takes them: a test of the screen without the kernel
--   key TEXT    TEXT as typed keys, straight into the soft keyboard's ring (TZ_KBD = "buf head tail", kbd.c);
--               \r = Enter
--   pad NAME N  the button NAME (a b select start up down left right) of pad 1 held for N frames, then let go
-- then prints between "@@BEGIN" and "@@END" the transcript (TZ_TRACE = the address of crt0.s con_trace: every
-- write to it is a character given to the console), the screen as text (TZ_TOP = the address of con_top), and
-- the memory of TZ_PEEK ("ADDR:LEN ..."). TZ_SNAP set: a PNG.
local cpu = manager.machine.devices[":maincpu"]
local sp = cpu.spaces["program"]

-- The keys of pad 1, the same as the Game Boy port (arch/z80-gb/mbc3a/tools/ctrlr/tizixgb.cfg), because the soft
-- keyboard is worked the same on both: A = the A key, B = S or Backspace, START = Enter, SELECT = Right Shift.
do
  local jp = manager.machine.ioport.ports[":ctrl1:joypad:JOYPAD"]
  local keys = { A = "KEYCODE_A", B = "KEYCODE_S OR KEYCODE_BACKSPACE", Start = "KEYCODE_ENTER",
                 Select = "KEYCODE_RSHIFT" }
  if jp then
    local inp = manager.machine.input
    for name, f in pairs(jp.fields) do
      for k, seq in pairs(keys) do
        if name == k or name == "P1 " .. k then
          f:set_input_seq("standard", inp:seq_from_tokens(seq))
          print("key " .. name .. " = " .. seq)
        end
      end
    end
  end
end

-- ---- the RAM at 0x6000 ----
local ram = {}
for b = 0, 3 do
  ram[b] = {}
  for i = 0, 0x1FFF do ram[b][i] = 0 end
end
local bank = 0
tap_rr = sp:install_read_tap(0x6000, 0x7FFF, "ram_r", function(offset, data, mask)
  return ram[bank][offset & 0x1FFF]
end)
tap_rw = sp:install_write_tap(0x6000, 0x7FFF, "ram_w", function(offset, data, mask)
  ram[bank][offset & 0x1FFF] = data & 0xFF
end)

-- ---- the SD card ----
local sd = { f = nil, cs = 1, rx = 0, nb = 0, tx = 0xFF, out = {}, cmd = {}, acmd = false, idle = true,
             wr = nil, wbuf = nil, reads = 0, writes = 0 }
local sdpath = os.getenv("TZ_SD") or ""
if sdpath ~= "" then sd.f = io.open(sdpath, "r+b") end

local function sd_queue(...)
  for _, v in ipairs({ ... }) do sd.out[#sd.out + 1] = v end
end

local function sd_command(c)
  local n, arg = c[1] & 0x3F, (c[2] << 24) | (c[3] << 16) | (c[4] << 8) | c[5]
  local acmd = sd.acmd
  sd.acmd = false
  if os.getenv("TZ_SDLOG") then print(string.format("SD CMD%d %08X", n, arg)) end
  sd_queue(0xFF)                                   -- one byte before the answer
  if n == 0 then
    sd.idle = true
    sd_queue(0x01)
  elseif n == 8 then
    sd_queue(0x01, 0x00, 0x00, 0x01, c[5])
  elseif n == 55 then
    sd.acmd = true
    sd_queue(sd.idle and 0x01 or 0x00)
  elseif n == 41 and acmd then
    sd.idle = false
    sd_queue(0x00)
  elseif n == 58 then
    sd_queue(sd.idle and 0x01 or 0x00, 0xC0, 0xFF, 0x80, 0x00)      -- bit 30: block addresses
  elseif n == 16 then
    sd_queue(0x00)
  elseif n == 17 then
    sd.f:seek("set", arg * 512)
    local d = sd.f:read(512) or ""
    sd.reads = sd.reads + 1
    sd_queue(0x00, 0xFF, 0xFE)
    for i = 1, 512 do sd.out[#sd.out + 1] = d:byte(i) or 0 end
    sd_queue(0xFF, 0xFF)
  elseif n == 24 then
    sd.wr = arg
    sd.wbuf = nil
    sd_queue(0x00)
  else
    sd_queue(0x04)                                 -- illegal command
  end
end

local function sd_byte(b)
  if sd.wr then
    if not sd.wbuf then
      if b == 0xFE then sd.wbuf = {} end
      return
    end
    sd.wbuf[#sd.wbuf + 1] = string.char(b)
    if #sd.wbuf == 514 then
      sd.f:seek("set", sd.wr * 512)
      sd.f:write(table.concat(sd.wbuf, "", 1, 512))
      sd.f:flush()
      sd.writes = sd.writes + 1
      sd.wr = nil
      sd_queue(0x05, 0x00, 0xFF)                   -- accepted, busy for a byte
    end
    return
  end
  if #sd.cmd == 0 and (b & 0xC0) ~= 0x40 then return end
  sd.cmd[#sd.cmd + 1] = b
  if #sd.cmd == 6 then
    sd_command(sd.cmd)
    sd.cmd = {}
  end
end

local miso = 1
local function sd_clock(cs, mosi)
  if cs ~= 0 then
    if sd.cs == 0 then sd.cmd, sd.nb, sd.out, sd.tx = {}, 0, {}, 0xFF end
    sd.cs = cs
    miso = 1
    return
  end
  sd.cs = 0
  miso = (sd.tx >> 7) & 1
  sd.tx = ((sd.tx << 1) | 1) & 0xFF
  sd.rx = ((sd.rx << 1) | mosi) & 0xFF
  sd.nb = sd.nb + 1
  if sd.nb == 8 then
    sd.nb = 0
    if sd.f then sd_byte(sd.rx) end
    sd.tx = table.remove(sd.out, 1) or 0xFF
  end
end

-- ---- the latch ----
local ffaddr = nil                                 -- a byte of the ROM that is 0xFF (CNROM: the value written is
for a = 0xFFF9, 0x8000, -1 do                      -- ANDed with the ROM's)
  if sp:read_u8(a) == 0xFF then ffaddr = a break end
end
local chr = 0
tap_lw = sp:install_write_tap(0x5000, 0x5FFF, "latch_w", function(offset, data, mask)
  bank = data & 3
  sd_clock((data >> 3) & 1, (data >> 2) & 1)
  local c = (data >> 4) & 3
  if c ~= chr then
    chr = c
    sp:write_u8(ffaddr, c)
  end
end)
tap_lr = sp:install_read_tap(0x5000, 0x5FFF, "latch_r", function(offset, data, mask)
  return (miso << 7) | 0x7F
end)

-- ---- the test harness ----
local actsfile = os.getenv("TZ_ACTS") or ""
if actsfile == "" then return end
local acts = {}
for l in io.lines(actsfile) do acts[#acts + 1] = l end
local log = {}
local tail = ""
local trace = tonumber(os.getenv("TZ_TRACE") or "")
if trace then
  tap_tr = sp:install_write_tap(trace, trace, "trace", function(offset, data, mask)
    local c = string.char(data & 0xFF)
    log[#log + 1] = c
    tail = (tail .. c):sub(-40)
  end)
end

-- TZ_OVL = the address of crt0.s ovl_cur: counts how often each overlay is read after which other one
local ovl_n, ovl_prev, ovl_total = {}, 0, 0
local ovl = tonumber(os.getenv("TZ_OVL") or "")
if ovl then
  tap_ov = sp:install_write_tap(ovl, ovl, "ovl", function(offset, data, mask)
    local k = ovl_prev .. ">" .. (data & 0xFF)
    ovl_n[k] = (ovl_n[k] or 0) + 1
    ovl_total = ovl_total + 1
    ovl_prev = data & 0xFF
  end)
end

-- pad 1 for the "pad" action: while pad_state is set, reads of 0x4016 give it (A first, as the console does)
local pad_state, pad_i = nil, 0
local pad_bit = { a = 0x80, b = 0x40, select = 0x20, start = 0x10, up = 0x08, down = 0x04, left = 0x02, right = 0x01 }
tap_pw = sp:install_write_tap(0x4016, 0x4016, "pad_w", function(offset, data, mask)
  if (data & 1) == 1 then pad_i = 0 end
end)
tap_pr = sp:install_read_tap(0x4016, 0x4016, "pad_r", function(offset, data, mask)
  if not pad_state then return end
  local b = (pad_state >> (7 - pad_i)) & 1
  if pad_i < 8 then pad_i = pad_i + 1 else b = 1 end
  return 0x40 | b
end)

local frames = 0
local function screen()
  local ppu = manager.machine.devices[":ppu"]
  local vs = ppu and ppu.spaces["videoram"]
  if not vs then return { "(no access to the PPU's memory)" } end
  local top = sp:read_u8(tonumber(os.getenv("TZ_TOP") or "0"))
  local rows = {}
  for r = 0, 27 do                                 -- crt0.s: CON_VIS rows of CON_COLS, CON_LEFT columns in
    local t = {}
    local base = 0x2000 + ((top + r) % 30) * 32
    for c = 1, 30 do
      local b = vs:read_u8(base + c)
      if b < 32 or b > 126 then t[#t + 1] = "#" else t[#t + 1] = string.char(b) end
    end
    rows[#rows + 1] = (table.concat(t):gsub("%s+$", ""))
  end
  while #rows > 0 and rows[#rows] == "" do rows[#rows] = nil end
  return rows
end

local function finish()
  print("@@BEGIN")
  print((table.concat(log):gsub("\r", "")))
  print("=== screen ===")
  print(table.concat(screen(), "\n"))
  print(string.format("=== %d frames (%.0f s) ===", frames, frames / 60))
  print(string.format("=== SD: %d blocks read, %d written ===", sd.reads, sd.writes))
  if ovl then
    local t = {}
    for k, v in pairs(ovl_n) do t[#t + 1] = string.format("%6d %s", v, k) end
    table.sort(t, function(x, y) return x > y end)
    print(string.format("=== overlays read: %d (previous>read) ===", ovl_total))
    for k = 1, math.min(#t, 20) do print(t[k]) end
  end
  for pk in (os.getenv("TZ_PEEK") or ""):gmatch("%S+") do
    local ad, ln = pk:match("([^:]+):(%d+)")
    ad = tonumber(ad)
    local t = {}
    for k = 0, tonumber(ln) - 1 do t[#t + 1] = string.format("%02X", sp:read_u8(ad + k)) end
    print(string.format("%04X: %s", ad, table.concat(t, " ")))
  end
  print("@@END")
  if (os.getenv("TZ_SNAP") or "") ~= "" then manager.machine.video:snapshot() end
  manager.machine:exit()
end

local until_max = tonumber(os.getenv("TZ_UNTIL_MAX") or "3000")   -- frames an "until" waits at most
local i, step = 1, 0
local feed, fpos = "", 1
emu.register_frame_done(function()
  frames = frames + 1
  if i > #acts then
    if i == #acts + 1 then finish() end
    i = i + 1
    return
  end
  local cmd, arg = acts[i]:match("^(%S+)%s*(.*)$")
  step = step + 1
  if cmd == "wait" then
    if step >= tonumber(arg) then i, step = i + 1, 0 end
  elseif cmd == "out" then
    if step == 1 then
      local t = {}
      for k = 1, tonumber(arg) do t[#t + 1] = string.format("line %d of %s: 0123456789 abcdefghijklm\n", k, arg) end
      feed, fpos = table.concat(t), 1
    end
    local buf, head, tl = (os.getenv("TZ_CON") or ""):match("(%d+) (%d+) (%d+)")
    buf, head, tl = tonumber(buf), tonumber(head), tonumber(tl)
    while fpos <= #feed do
      local h = sp:read_u8(head)
      local nx = (h + 1) & 63
      if nx == sp:read_u8(tl) then break end
      sp:write_u8(buf + h, feed:byte(fpos))
      sp:write_u8(head, nx)
      fpos = fpos + 1
    end
    if fpos > #feed and sp:read_u8(head) == sp:read_u8(tl) then i, step = i + 1, 0 end
  elseif cmd == "key" then
    if step == 1 then feed, fpos = arg:gsub("\\r", "\r"):gsub("\\e", "\27"), 1 end
    local buf, head, tl = (os.getenv("TZ_KBD") or ""):match("(%d+) (%d+) (%d+)")
    buf, head, tl = tonumber(buf), tonumber(head), tonumber(tl)
    while fpos <= #feed do
      local h = sp:read_u8(head)
      local nx = (h + 1) & 7
      if nx == sp:read_u8(tl) then break end
      sp:write_u8(buf + h, feed:byte(fpos))
      sp:write_u8(head, nx)
      fpos = fpos + 1
    end
    if fpos > #feed then i, step = i + 1, 0 end
  elseif cmd == "pad" then
    local name, n = arg:match("(%S+)%s+(%d+)")
    if step <= tonumber(n) then pad_state = pad_bit[name] else pad_state = 0 end
    if step > tonumber(n) + 2 then pad_state, i, step = nil, i + 1, 0 end
  elseif cmd == "until" then
    local t = tail:gsub("[\r\n]+$", "")           -- the end of a line counts as its end
    if t:sub(-#arg) == arg or step >= until_max then i, step = i + 1, 0 end
  else
    i, step = i + 1, 0
  end
end)
