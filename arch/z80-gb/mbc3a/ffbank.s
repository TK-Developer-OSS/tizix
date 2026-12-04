;===================================================================
; ffbank.s - calling FatFs in its two ROM banks (tools/ffbank.py splits src/ff.c into _FFA and _FFB)
;
;   ___ffk2 / ___ffk3   from the kernel: de = the function in bank 2 / 3. The arguments stay on the stack as
;                       they are: the return address is taken off and kept in ff_rk[the running block], the bank is
;                       mapped, the function is called (so it sees its arguments where a call puts them), then
;                       bank 1 (the kernel) is mapped again and the kept address is returned to.
;   ___ffx3             from bank 2 to bank 3 (f_open -> follow_path etc.): the same, kept in ff_rx, and bank 2
;                       again after it.
;   Per block, because a process may be switched out inside FatFs and another one may call it; one level each
;   is enough (FatFs never calls the kernel back, bank 3 never calls bank 2, and the interrupts never call FatFs).
;   HB_ROM is written before the MBC so that an interrupt in between saves and restores the right bank.
;   The result (E, DE or DEHL) is left alone: only A and BC are used on the way back.
;   This file is in ROM bank 0.
;===================================================================
        .module ffbank

MBC_ROMBANK = 0x2000
HB_ROM      = 0x85          ; crt0.s
KW_CURRENT  = 0xD418        ; src/kmem.h (ARCH_Z80_GB)
NBLK        = 5
FFA_BANK    = 2
FFB_BANK    = 3

        .area   _DATA
ff_rk:  .ds     2 * NBLK
ff_rx:  .ds     2 * NBLK

        .area   _CODE

; hl = &tbl[the running block]
        .macro  SLOT tbl
        ld      a, (KW_CURRENT)
        add     a, a
        add     a, #<tbl
        ld      l, a
        ld      a, #>tbl
        adc     a, #0
        ld      h, a
        .endm

        .macro  BANKCALL tbl, bank, back
        SLOT    tbl
        pop     bc              ; the caller's return address
        ld      a, c
        ld      (hl+), a
        ld      (hl), b
        ld      a, #bank
        ldh     (HB_ROM), a
        ld      (MBC_ROMBANK), a
        ld      h, d
        ld      l, e
        rst     0x08            ; call hl
        ld      a, #back
        ldh     (HB_ROM), a
        ld      (MBC_ROMBANK), a
        push    hl
        SLOT    tbl
        ld      a, (hl+)
        ld      b, (hl)
        ld      c, a
        pop     hl
        push    bc
        ret
        .endm

___ffk2::
        BANKCALL ff_rk, FFA_BANK, 1
___ffk3::
        BANKCALL ff_rk, FFB_BANK, 1
___ffx3::
        BANKCALL ff_rx, FFB_BANK, FFA_BANK
