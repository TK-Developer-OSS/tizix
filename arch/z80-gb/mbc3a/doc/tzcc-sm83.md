# tzcc for the SM83: position-independent commands on the Game Boy (built: BC base, see README)

Goal: a command is placed anywhere at run time (kexec decides), as on z80pack, without patching the image.
The way of tzcc (tzcc/readme.md, tzcc/tizix.c): the compiler writes the PIC itself; no after-the-fact patching of
SDCC output, no relocation table.

## What z80pack does (the model to keep)

- Image linked at 0, all labels are offsets. At run time every address that is made (data, string, label,
  call, jp) gets the base added. Base = IY, set by the kernel in the first context, never touched by the command.
- Scalars (and, with the IX trick, all locals) are reached with `(ix+d)`, IX = IY + offset of the variable area, so
  most accesses do not pay the base add. Arrays, strings, long and calls pay it.
- jr / djnz stay relative; the ones pushed out of range by the glue are made indirect afterwards (jrfix.py).
- Fixed kernel entries are called as they are; the DRIVER table is reached through trampolines in crt0.

## What the SM83 lacks

No IX, no IY, no `(ix+d)`, no `ex (sp),hl`, no `ld de,(nn)`. It has `ldhl sp,d`, `add sp,e`, `ld (nn),sp`,
`ldh a,(n)` (2 bytes, HRAM) and `jp (hl)`.

## Design

1. **Base in BC** (the place IY has on the Z80), copied in HRAM `gb_base` (2 bytes at 0xFF80..). The generated code
   never uses BC for anything else. A call may spoil BC (the kernel is SDCC code), so, as tzcc does with IX, the
   base is put back from `gb_base` at function entry and right after every call. The interrupt saves BC as
   part of the context, kexec sets it in the first context. Commands never write `gb_base`.
2. **Locals on the stack**, reached with `ldhl sp,d` (the tzcc "plan B", which on the Z80 is the IX frame). Position
   independent by themselves and re-entrant; no base add.
3. **Globals, strings, labels**: `ld hl,#sym` then `add hl,bc` (4 bytes per use against 15 on the Z80). If BC as
   the base costs more than it gives (measured on the first programs), the fallback is `call __bhl` in bank 0.
4. **Calls and jumps out of jr range**: `ld hl,#sym / add hl,bc / call ___sdcc_call_hl` (0x0008, `jp (hl)`), then
   the base is put back from `gb_base`. jr / jr cc stay as they are; a
   jrfix.py like pass makes the out-of-range ones indirect.
5. **Kernel entries**: the fixed numbers of crt0.s (0x0150..) and drv_tbl, direct, as now (gbsyms.s).
6. **Code and data in one image** (as on the Z80). Executing from ROM (two bases, one for code and one for data)
   is a later step and needs `__bhl` variants.
7. **Runtime**: crt0_tizix.s equivalents for the SM83 (printf, string, ctype, 32-bit helpers: tzcprintf.s,
   tzcstr.s, tzcctype.s ...). The Z80 ones are about 2500 lines of assembly and are rewritten, not ported
   mechanically.

## What it buys

- Commands at any 4KB (or smaller) place inside the 8KB block: several small commands per SRAM bank, so more
  processes than the four banks.
- `vi` with its text buffer beside it in the same bank, without squeezing the image under 7872 bytes.
- The kexec of the Z80 (blocks side by side, argv at the top, IY = base) can be used almost as it is.

## Cost and risks

- A new backend in tzcc (`gen_sm83.c`): expression codegen, long, the glue, the peephole, the runtime.
- Each global access is 6 bytes with a call (about 25 cycles); locals are cheap. The SM83 runs at 4 MHz.
- `__bhl` / `__cbase` must live in ROM bank 0 (always mapped). Interrupts may come in the middle of a glue
  sequence: the helpers keep every register and the flags.
- tzcc has no struct nesting, no long multiply/divide/shift, no multidimensional arrays: unchanged here.

## Order of work

1. gbtest: a tiny tzcc program (putchar loop) through the new backend, run on MAME at two different bases.
2. `gb_base` in the context, `__bhl`, `__cbase`, kexec placing at 4KB halves.
3. The runtime, then the coreutils one by one, with the regression test (python/test_z80_gb.py).
4. `vi` with a text buffer in the same bank.
