# Nintendo NES / Famicom (arch/m6502/nes)

tizix on an NES / Famicom: Ricoh 2A03 (a 6502 at 1.79MHz), 2KB RAM, a tile-only picture processor, no keyboard.
The cartridge is of our own design: 32KB PRG ROM, 32KB CHR ROM, 32KB SRAM in four 8KB banks, an SD card.
It runs on MAME (`nes`) to the shell; `make ARCH=m6502 selftest` is the test and prints `selftest: PASS`.
It has never run on a real console: the cartridge has not been built yet.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Build | `make ARCH=m6502` (`DEVICE=nes`) → `arch/m6502/nes/tizix.nes` | SDCC 4.5.0 (`-mmos6502`). `tools/mknes.py` makes the iNES image: PRG ROM 32KB, CHR ROM 32KB, mapper 3 (CNROM), vertical mirroring. |
| SD image | `make ARCH=m6502 run` → `build/arch/m6502/nes/obj/sd.img` | A 16MB FAT16 image with `/bin` (32 commands), `/etc`, `/var/log`, `/root`. |
| Kernel start | `crt0.s` | Reset, the NMI (60Hz: console output, the tick, the pad), the RAM bank switch, the SD card SPI by bit-banging, `kyield`. |
| Console output | `con.c`, `crt0.s` | Characters go to a ring; the NMI puts them on the background layer. 30x28 text. `con.c` turns the few ANSI sequences `vi` needs into one-byte codes. |
| Keys | `kbd.c` | The Game Boy port's soft keyboard, worked with the pad, in the second name table. |
| Disk | `diskio.c`, `ff.c` | An SD card in SPI mode through the latch at 0x5000; one drive. `ff.c` is this port's own copy of FatFs, arranged as overlays. |
| Overlays | `overlays.txt`, `tools/ovl.py` | All of FatFs leaves the PRG ROM for the CHR ROM as 16 overlays. Each leaves a 6-byte entry in the PRG ROM. |
| Compiled stack | `tools/cstack.py`, `cscalls.asm` | Overlays SDCC's per-function static memory by call depth. |
| Commands | `gate.c`, `rt.c`, `exports.txt`, `tools/ksyms.py`, `tools/mkbin.py` | Commands are linked at 0x6000 (an SRAM bank) against the kernel's own map. `gate.c` is the entry a command calls. |
| Devices | `dev_nes.c` | No devices yet: `src/dev.c` does not compile for the 6502 with SDCC 4.5.0. |
| Font | `tools/mkchr.py` | The Game Boy port's font (`arch/z80-gb/mbc3a/font.h`) as NES tiles. |
| Build checks | `tools/checkmap.py`, `tools/negidx.py` | Stop the build when a part does not fit, or when a source uses a negative constant index. |
| Emulator glue | `tools/run.py`, `tools/run.lua` | `run.lua` plays the cartridge's own logic on MAME: the latch, the RAM banks, the SD card. |
| Self test | `selftest.c` | A kernel (`SELFTEST=1`) that does file operations through every overlay, then the SD image is checked. |

Cartridge latch at 0x5000:

| Access | Bits |
| --- | --- |
| Write | bit0-1 = SRAM bank at 0x6000, bit2 = MOSI, bit3 = SD /CS, bit4-5 = CHR ROM bank (bank 0 holds the font) |
| Read | bit7 = MISO; bits 6-0 are not driven |

Memory map:

| Address | Use |
| --- | --- |
| 0x0000-0x00B3 | Kernel zero page |
| 0x00B4-0x00DF | A command's zero page (44 bytes) |
| 0x0100-0x01FF | Stack page: 64 bytes for each of the 4 tasks |
| 0x0200-0x077F | Kernel C statics (the compiled stack pools) |
| 0x0780-0x07FF | Hot kernel work area (task table, ticks) |
| 0x5000 | The latch (write) and the MISO buffer (read) |
| 0x6000-0x7FFF | SRAM, one 8KB bank mapped. Bank 0: task contexts at 0x6000 (160 bytes each), overlay slot 0x7000-0x7FFF. Banks 1-3: one process each. |
| 0x8000-0xFFFF | PRG ROM: kernel, system calls, C library, overlay entries |

## Implementation notes

- **A compiled stack.**  SDCC gives every function its own static memory.  The kernel would ask for 671 bytes of zero
  page and 1.4KB elsewhere.  `tools/cstack.py` builds the call graph and places each function after its deepest
  caller, so only the deepest chain costs memory (137 bytes of zero page, 463 elsewhere).  No recursion is allowed.
- **Tasks change only in `kyield`.**  The NMI never switches tasks.  So the kernel's C, whose locals are static, is
  never entered by two tasks at once.  The memory of functions that can reach `kyield` is saved per task in bank 0.
- **FatFs runs from the CHR ROM.**  The PRG ROM holds the kernel but not FatFs.  An overlay is copied into the 4KB slot
  when called.  Small helpers get a private copy in each overlay, so one overlay never reads another to call them.
- **Reading the CHR ROM.**  It can be read only through the picture processor, while it is not drawing.  The NMI reads
  an overlay in vertical blank.  With the keyboard shown, it also reads in the keyboard's rows, which go black briefly.
- **An overlay cache.**  While the keyboard is hidden, each overlay is copied into an SRAM bank no process uses, and
  read back from there.
- **The latch is the SPI clock.**  Every write to 0x5000 is one SCK pulse (SPI mode 3).  The card ignores it while /CS
  is high, and the bank is never changed while /CS is low.  The latch cannot be read back, so `io_shadow` keeps it.
- **Commands never share memory with the kernel.**  A command runs in its own bank at 0x6000, where bank 0 also sits.
  `gate.c` copies paths and buffers into bank 0 through a bridge in the console's RAM, then maps the kernel's bank.
- **Commands are built for one kernel.**  `tools/ksyms.py` takes the addresses of the exported entries from the
  kernel's map.  A new kernel needs new commands.
- **The soft keyboard needs a sprite 0 wait.**  The NES has no interrupt for a screen line.  The NMI waits for sprite 0
  to switch to the keyboard's name table.  That wait takes most of the CPU while the keyboard is shown.
- **Pipes go through a file.**  `A | B` runs A into a temporary file, then B from it: there is no free bank for a pipe
  buffer.
- **A compiler bug check.**  SDCC 4.5.0 for the 6502 compiles `p[-1]` as `p[1]`.  `tools/negidx.py` refuses such
  sources before they are compiled; write `*(p - 1)`.

## Running it

- `make ARCH=m6502 run` builds the ROM and the SD image and opens MAME in a window (`tools/run.py`).  MAME runs at
  the lowest priority (`nice -n 19`; `TZ_NICE=0` for none).  `MAME=` picks the MAME binary.
- No ROM image is needed.  MAME 0.264 was used.  `run.lua` keeps its pad settings in its own `cfg` directory under
  `build/`, apart from the user's settings for `nes`.
- Keys (as on the Game Boy port): the arrows = the d-pad, A = button A (type the key), S or Backspace = B (backspace),
  Enter = START (Enter), Right Shift = SELECT (hide or show the keyboard).  The pages are abc, ABC and #@!, with SPC,
  ^C and ESC.
- Hide the keyboard with SELECT for speed: everything runs faster without the sprite 0 wait.
- `tools/run.py --headless` runs MAME with no window and no throttle.  It types into the soft keyboard's ring and
  prints the console transcript and the screen as text.  `--until`, `--do`, `--shot` and `--peek` are its options.
- `make ARCH=m6502 selftest` builds the self-test kernel, runs it headless, then checks the SD image with mtools.
- It is slow: about 7 seconds to boot (18 the first time on a new SD image), a second or more for a small command.

## Open issues

Provisional (check on a real cartridge):
- The whole cartridge: the latch, the RAM banks, the CHR bank switch and the bit-banged SD card are known only
  through `run.lua`.
- Reading the CHR ROM during the keyboard's rows, and the sprite 0 timing, on a real picture processor.

Known problems:
- `wc` on a 16KB file takes about 40 seconds with the keyboard hidden: it reads one character at a time.
- Three processes at most (the shell and two commands).
- The shell's history is off (`-DNO_HISTORY`): writing it after every command read about 27 overlays, about 9 s.

Not done: devices under `/dev` (`dev_nes.c` is empty), shell history, command overlays (`callovl` is not supported),
the real cartridge.
