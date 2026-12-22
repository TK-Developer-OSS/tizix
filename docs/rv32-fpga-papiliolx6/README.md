# RISC-V on the Papilio Pro FPGA (arch/rv32-fpga-papiliolx6)

tizix on a NEORV32 RISC-V core (RV32IM with Zicsr, M mode only) in the Papilio Pro's Spartan-6 XC6SLX9: 8MB SDRAM (Micron MT48LC4M16), a UART console through the FT2232, a 4MB RAM disk.
The board runs at 64MHz from the 32MHz oscillator through a PLL; the simulation runs at 10MHz.
It runs in simulation (NEORV32 converted to Verilog by GHDL, run on Verilator), where `python3 python/test_rv32_fpga_sim.py` passed 8/8 with no SDRAM protocol errors.
It also boots on the real Papilio Pro to the shell, through a UART boot loader; 2Mbaud has been checked on the board.
The kernel side is shared with `rv32-qemu`; only `plat.h`, `console.c` and `kmain.c` differ.  The main README does not list this port yet.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Build output | `make ARCH=rv32-fpga-papiliolx6` → `build/arch/rv32-fpga-papiliolx6/obj/kernel.elf`, `disk.img`, `ram.hex` | `ram.hex` is the kernel (from 0) and the disk (from 0x200000) as 32-bit words for `$readmemh` (`tools/mkhex.py`). |
| CPU top | `fpga/tizix_top.vhd` | NEORV32 with UART0 and the CLINT; RAM sits behind the external bus (XBUS).  `LOADER=false` boots from 0x80000000, `LOADER=true` from the loader in the IMEM ROM. |
| Board top | `fpga/papilio_top.v`, `fpga/papilio_pro.ucf` | 32MHz → PLL → `CLK_HZ` and a phase-shifted SDRAM clock; a power-on reset about 2ms after PLL lock; the SDRAM controller; the LED lights when SDRAM init is done. |
| SDRAM controller | `fpga/sdram_psram.v` | Makes the 16-bit SDR SDRAM look like a PSRAM to the XBUS: init, refresh, one ACTIVE → READ/WRITE (burst 2, auto precharge) per 32-bit word.  CAS latency 2. |
| Boot loader | `fpga/loader/` | A small program in the 4KB IMEM ROM: prints a UART check line, zeroes all 8MB of SDRAM, prints `TZLD`, then takes commands. |
| Upload | `tools/upload.py` | Sends the kernel and the disk to the loader in 1KB frames with a XOR check, then `G`. |
| Kernel start, traps | `crt0.S`, `kmain.c` | Same as `rv32-qemu`: hart 0 only, a 144-byte context per trap, the shared scheduler picks the next SP. |
| Console | `console.c` | NEORV32 UART0.  Transmit polled; receive by interrupt (FIRQ2) into a 256-byte ring. |
| Disk | `diskio.c` | A RAM disk at 0x80200000 (4MB). |
| Timer | `kmain.c` | CLINT `mtimecmp`; `mtime` counts at the CPU clock (`CLK_HZ`).  `TICK_HZ=100` by default. |
| Simulation | `fpga/tb.v`, `fpga/sdram_model.v`, `fpga/build_sim.sh` | A 10MHz test bench with the controller and a behavioural SDRAM model that reports protocol errors. |
| Bitstream | `fpga/build_ise.sh` | GHDL (NEORV32 → Verilog), then ISE 14.7 under Wine: xst, ngdbuild, map, par, bitgen → `top.bit`. |

Memory map:

| Address | Use |
| --- | --- |
| 0x80000000-0x800FFFFF | Kernel code, data and BSS; the stack grows down from 0x80100000 |
| 0x80100000-0x801FFFFF | Process slots, 64KB each (`PLAT_NSLOT=16`) |
| 0x80200000-0x805FFFFF | RAM disk (4MB) |
| up to 0x807FFFFF | End of the 8MB SDRAM |
| 0xF0000000 | Board control register: bits 2:0 = SDRAM read capture beat (board top only) |
| 0xFFF40000 | CLINT (`mtimecmp` at +0x4000, `mtime` at +0xBFF8) |
| 0xFFF50000 | UART0 (+0 CTRL, +4 BAUD, +8 DATA) |

Loader commands (all numbers little endian):

| Command | Bytes | Reply |
| --- | --- | --- |
| Write | `W` addr(4) len(4) data xor(1), len up to 1024 | `K`, or `E` on a range or XOR error |
| Read back | `R` addr(4) len(4) | the data, then its XOR |
| Capture beat | `C` value(1) | `K` |
| Go | `G` | `GO`, then a jump to 0x80000000 |

## Implementation notes

- **A PSRAM-style SDRAM controller.**  Each access opens a row, moves one 32-bit word as a burst of two, and closes it with
  auto precharge.  It is slower than keeping rows open, but there is no conflict with refresh to think about.  The XBUS
  strobe lasts one cycle, so the request is latched and held until the access ends.  Init wait and refresh interval come
  from `CLK_HZ`; `ROW_BITS` / `COL_BITS` adapt it to another chip.
- **The read capture beat is a register.**  The board needed the read data one beat earlier than the simulation (3 in
  simulation, 2 by default on the board).  It is now set at run time (`C` in the loader), so it can be tried without a
  new bitstream.  `tools/memtest.py` writes and reads back patterns to tell clock phase problems from pin problems.
- **The loader zeroes SDRAM.**  The FAT code relies on the free part of the RAM disk being 0, so the loader clears all 8MB,
  and `upload.py` skips all-zero 1KB chunks.
- **UART receive by interrupt.**  The NEORV32 receive FIFO holds only 16 words, and slow SDRAM work lost pasted text.  The
  ISR moves the FIFO into a 256-byte ring.  Readers also drain the FIFO first, so a missed interrupt loses nothing.
- **CR+LF counts as one Enter.**  Terminals such as miniterm send CR+LF; the LF right after a CR is dropped.
- **One kernel for QEMU and the FPGA.**  The FPGA port starts at 0x80000000 like QEMU virt, so the code and the loader
  format are the same as `rv32-qemu` (PC-relative code, `TZR1` commands relocated by comparing two links).
- **The test bench feeds the UART from a file.**  `+IN=` sends a byte stream to UART RX, where byte 0xFF means a 200ms
  pause.  `+HEX=` puts the memory image straight into the SDRAM model through a back door.

## Running it

- Tools: `riscv64-unknown-elf-gcc`, GHDL and Verilator for simulation, ISE 14.7 (under Wine) for the bitstream, and the
  NEORV32 sources (`build_sim.sh` names commit 87c8c98; set `N32=`).  Python with pyserial for the board tools.
- Simulation: `fpga/build_sim.sh [dir]` builds `simv` (`LOADER=1` for the loader version), then
  `python3 python/test_rv32_fpga_sim.py` (set `SIMV=` to the `simv` path).  `SLOW=` stretches the waits, `GAP=` spaces the
  characters.  Every access goes through the SDRAM model, so the run is slow.
- The default build is for the 10MHz simulation.  For the board, pass the clock and use a separate `OBJ`:
  `make ARCH=rv32-fpga-papiliolx6 CLK_HZ=64000000 OBJ=../../build/arch/rv32-fpga-papiliolx6/obj-64mhz`.  `UART_BAUD=`
  sets the baud rate (default 115200).
- Bitstream: `fpga/build_ise.sh [dir]`.  `CLK=` (default 64000000) sets the clock, and the PLL multiplier and divider are
  chosen from it unless `PLL_MULT` / `PLL_DIV` are given; `SD_PHASE=` shifts the SDRAM clock; `BAUD=` sets the loader's
  baud rate.  Keep `CLK_HZ` the same in the loader, NEORV32, `papilio_top` and the kernel build.  It starts its own Xvfb.
- The sources do not say which tool writes `top.bit` to the board.
- On the board: reset it, then `tools/upload.py kernel.bin disk.img --port /dev/ttyUSB0 [--baud ...]`.  It waits for `TZLD`,
  sends the frames (three tries each) and sends `G`.  `--emit stream.bin` only writes the stream (for the simulation),
  `--no-go` leaves out `G`.  `kernel.bin` is made by the `ram.hex` rule (`objcopy -O binary`).
- `tools/memtest.py --port ...` must run right after `TZLD`, before `G`.  `--cap` sets the capture beat first.
- The disk is RAM: everything written is lost at reset.

## Open issues

Provisional:
- The board defaults are capture beat 2 and `SD_PHASE=0`.  How much timing margin they leave is not known.

Known:
- No persistent storage: the disk is uploaded at every boot and lost at reset.
- `diskio.c` and `link.ld` still carry comments or settings copied from `rv32-qemu` (QEMU's loader, 128MB RAM); `link.ld` is
  not the script the Makefile uses.
- The UART divider has no prescaler selection: a baud rate too low for `CLK_HZ` stops the build.

Not done: an SD card or flash disk, the main README entry and `python/run_regress.sh`, U mode or memory
protection.
