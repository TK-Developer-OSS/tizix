# RISC-V on QEMU (arch/rv32-qemu)

tizix on a 32-bit RISC-V (RV32IM with Zicsr) in QEMU's `riscv32 virt` machine: 128MB RAM, an NS16550 UART console, a 16MB RAM disk.
It runs in M mode only, with `-bios none` (no OpenSBI); processes run in M mode too.
It is the software forerunner of the FPGA port (`rv32-fpga-papiliolx6`), which shares its kernel side; only the board layer differs.
`python3 python/test_rv32_qemu.py` passed 8/8 when the port was added: external command loading and relocation, pipes, preemption (`sleep`), FAT writes, `tzsh`.
It is QEMU only; the main README does not list it yet.

## Structure

| Part | Where | What it does |
| --- | --- | --- |
| Build output | `make ARCH=rv32-qemu` → `build/arch/rv32-qemu/obj/kernel.elf` and `disk.img` | The kernel ELF, and a 16MB FAT disk image with the commands (`../common-gcc.mk`).  The build fails if the kernel passes 1MB minus the 16KB stack. |
| Boot | QEMU `-kernel`, `crt0.S` | QEMU loads the ELF at 0x80000000.  `_start` parks every hart but hart 0, sets the stack and `mtvec`, clears BSS, and calls `kmain`. |
| Kernel start | `kmain.c` | Arms the first tick and enters the shared `init()` (`kernel_init`, then the shell). |
| Trap entry | `crt0.S` | Saves x1-x31, `mepc`, `mstatus` (144 bytes) on the current stack, passes the SP to `sched_tick_sp` (`src/kernel.c`), and `mret`s to the SP it gets back. |
| Console | `console.c` | The NS16550 at 0x10000000, polled both ways. |
| Disk | `diskio.c` | A RAM disk at 0x82000000, placed by QEMU's `-device loader`.  Also `/dev/fda` / `/dev/fdb` (one medium). |
| Timer | `kmain.c` | CLINT `mtimecmp`, `mtime` at 10MHz.  `TICK_HZ=100` by default. |
| Command loader | `loader.c`, `tools/mkcmd.py` | External commands in our own `TZR1` format with a relocation table. |
| System calls | `user/usyscall.S`, `crt0.S` | `ecall` with a0 = function (0 = exit, -1 = yield, others go to `sys_call`), a1-a4 = arguments, result in a0. |

Memory map (QEMU virt):

| Address | Use |
| --- | --- |
| 0x02000000 | CLINT (`mtimecmp` at +0x4000, `mtime` at +0xBFF8, both 64 bit) |
| 0x10000000 | NS16550 UART (byte-wide registers; +0 RBR/THR, +5 LSR) |
| 0x80000000-0x800FFFFF | Kernel code, data and BSS; the stack grows down from 0x80100000 |
| 0x80100000- | Process slots, 64KB each (`PLAT_NSLOT=16`) |
| 0x82000000- | Disk image (16MB) |

Inside a slot: the image (up to 0x8000 bytes with BSS), then argv and the argument strings, then the stack down from the
top, with the first context just below the top.

## Implementation notes

- **PC-relative code.**  0x80000000 is outside the signed 32-bit range that `lui` can reach, so everything is built with
  `-mcmodel=medany`.  Commands also use `-mno-relax` and no gp-relative code, so their code works at any address.
- **Relocation by linking twice.**  Each command is linked at 0x10000 and 0x20000.  `tools/mkcmd.py` compares the two raw
  images: a word that differs by exactly the distance holds an address, an equal word is a constant, and anything else is
  an error (a wrong compile flag).  The loader adds the load offset to the listed words and never rewrites instructions.
- **One trap path.**  Timer interrupts, `ecall` and the voluntary yield all go through the same entry, which saves the full
  context on the current stack and lets the shared scheduler pick the next SP.
- **Safe 64-bit compare on RV32.**  `mtimecmp` is written high half to the maximum first, then the low half, then the real
  high half, so it never passes through a small value.  The next deadline is the previous one plus one tick, so the tick
  does not drift.
- **Only the board layer is per machine.**  The CLINT and UART addresses, the UART registers and the memory size are in
  `plat.h`, `console.c` and `kmain.c`.  The FPGA port differs from this one only there.
- **Exceptions are reported raw.**  A fault prints `*** EXC cause=...` with the cause, `mepc`, `mtval`, `ra` and `sp`
  straight to the UART and stops; the test fails on any `EXC` in the output.

## Running it

- Tools: `riscv64-unknown-elf-gcc` (built for `-march=rv32im_zicsr -mabi=ilp32`), `qemu-system-riscv32`, and `mkfs.fat` /
  mtools for the disk image.
- `make ARCH=rv32-qemu run` starts QEMU: `-M virt -bios none -nographic -m 128M`, the kernel ELF, and the disk at 0x82000000.
  Quit with Ctrl+A X.
- `python3 python/test_rv32_qemu.py` builds, boots and types eight commands: `hello`, `echo abc | cat`, `sleep 2`, `uptime`,
  a file write and read under `/root`, `ls /bin | wc` (38 entries), and `tzsh -c`.
- Writes to the disk only change RAM.  They are lost when QEMU stops.
- `TICK_HZ` should divide 100: the commands' `getticks` (`user/stdio.h`) multiplies the raw tick by 100 / `TICK_HZ`.

## Open issues

Known:
- The disk does not persist (RAM only).
- The console is polled; there is no UART receive interrupt (the FPGA port has one).
- `link.ld` (128MB RAM, a 16KB stack after BSS) is not the script the Makefile uses (`link-kernel.ld`).

Not done: U mode or memory protection (all code runs in M mode), more than one hart, networking, a virtio disk, a place
in the main README's list of ports and in `python/run_regress.sh`.
