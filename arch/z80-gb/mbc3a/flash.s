;===================================================================
; flash.s - program / erase / copy the cartridge flash (M29F160, the same chip the program is read from)
;
;   unsigned char gb_flash(unsigned op, unsigned bank, unsigned off, const unsigned char *src, unsigned n, unsigned sbank)
;     op 0 = program n bytes from src (RAM: the work RAM, or the SRAM block mapped now) to ROM bank `bank` at offset
;            off (0..0x3FFF)
;     op 1 = erase the 64KB sector that holds the bank (off, src, n are not used)
;     op 2 = copy n bytes from ROM bank `sbank` offset `src` (0..0x3FFF) to ROM bank `bank` at offset off
;     Bytes of 0xFF are not programmed (the flash is 0xFF after an erase). Returns 0 when the chip said done,
;     1 when it did not in time. The interrupts are off for the whole call: diskio.c gives 64 bytes at a time
;     (an erase keeps them off for its time, about a second on the chip: the whole chip answers status meanwhile).
;   While the chip is in command mode every read of it gives status instead of code, so the routine is copied
;   to the work RAM (_fa_code) and runs there with the interrupts off; it maps the bank at 0x4000, writes the
;   AMD command cycles (the unlock addresses 0xAAA / 0x555 in the window, which are not the MBC registers at 0x2000),
;   polls DQ7, resets the chip (0xF0) and maps the caller's ROM bank (HB_ROM) again. The MBC takes the writes at
;   0x4000-0x5FFF as an SRAM bank too: the SRAM bank is set again before each byte is read from it, and at the end.
;   ROM bank 0 (diskio.c calls it from FatFs's banks). --sdcccall 0: the arguments are 2 bytes each on the stack.
;===================================================================
        .module flash
        .globl  _gb_flash
        .globl  _gb_mapblk

MBC_ROMBANK = 0x2000
MBC_RAMBANK = 0x4000
HB_ROM      = 0x85          ; crt0.s

        .area   _DATA
_fa_op:   .ds   1
_fa_bank: .ds   1
_fa_dst:  .ds   2
_fa_src:  .ds   2
_fa_n:    .ds   2
_fa_sbank: .ds  1
_fa_sram: .ds   1
_fa_rc:   .ds   1
_fa_ready: .ds  1               ; the routine is in the work RAM already
_fa_code: .ds   (fl_end - fl_tmpl)

        .area   _CODE
_gb_flash::
        ldhl    sp, #2
        ld      a, (hl+)
        ld      (_fa_op), a
        inc     hl
        ld      a, (hl+)
        ld      (_fa_bank), a
        inc     hl
        ld      a, (hl+)
        ld      (_fa_dst), a
        ld      a, (hl+)
        add     a, #0x40        ; the window
        ld      (_fa_dst+1), a
        ld      a, (hl+)
        ld      (_fa_src), a
        ld      a, (_fa_op)
        cp      a, #2
        ld      a, (hl+)
        jr      NZ, 3$
        add     a, #0x40        ; op 2: the source is in the window too
3$:     ld      (_fa_src+1), a
        ld      a, (hl+)
        ld      (_fa_n), a
        ld      a, (hl+)
        ld      (_fa_n+1), a
        ld      a, (hl)
        ld      (_fa_sbank), a
        ld      a, (_gb_mapblk)  ; the SRAM bank register for the block mapped now
        or      a, a
        jr      Z, 4$
        dec     a
4$:     ld      (_fa_sram), a
        ld      a, (_fa_ready)
        or      a, a
        jr      NZ, 2$
        inc     a
        ld      (_fa_ready), a
        ld      hl, #fl_tmpl
        ld      de, #_fa_code
        ld      bc, #(fl_end - fl_tmpl)
1$:     ld      a, (hl+)
        ld      (de), a
        inc     de
        dec     bc
        ld      a, b
        or      a, c
        jr      NZ, 1$
2$:     di
        call    _fa_code
        ld      a, (_fa_sram)    ; the SRAM bank again
        ld      (MBC_RAMBANK), a
        ei
        ld      a, (_fa_rc)
        ld      e, a
        ld      d, #0
        ld      h, d
        ld      l, e
        ret

; ---- the routine that runs in RAM: only jr, only absolute RAM data ----
fl_tmpl:
        ld      a, (_fa_op)
        cp      a, #1
        jr      Z, fl_erase
        ld      a, (_fa_src)
        ld      l, a
        ld      a, (_fa_src+1)
        ld      h, a
        ld      a, (_fa_dst)
        ld      e, a
        ld      a, (_fa_dst+1)
        ld      d, a
fl_pl:  ld      a, (_fa_n)
        ld      b, a
        ld      a, (_fa_n+1)
        or      a, b
        jr      Z, fl_ok
        ld      a, (_fa_op)
        or      a, a
        jr      NZ, fl_fc
        ld      a, (_fa_sram)
        ld      (MBC_RAMBANK), a ; program: the source may be in the SRAM
        jr      fl_rd
fl_fc:  ld      a, (_fa_sbank)
        ld      (MBC_ROMBANK), a ; copy: the source bank
fl_rd:  ld      b, (hl)
        ld      a, b
        inc     a
        jr      Z, fl_pd        ; 0xFF: nothing to program
        ld      a, (_fa_bank)
        ld      (MBC_ROMBANK), a
        ld      a, #0xAA
        ld      (0x4AAA), a
        ld      a, #0x55
        ld      (0x4555), a
        ld      a, #0xA0
        ld      (0x4AAA), a
        ld      a, b
        ld      (de), a
        ld      c, #0
fl_pw:  ld      a, (de)
        xor     a, b
        and     a, #0x80
        jr      Z, fl_pd
        dec     c
        jr      NZ, fl_pw
        jr      fl_fail
fl_pd:  inc     hl
        inc     de
        ld      a, (_fa_n)
        sub     a, #1
        ld      (_fa_n), a
        ld      a, (_fa_n+1)
        sbc     a, #0
        ld      (_fa_n+1), a
        jr      fl_pl
fl_fail:
        ld      a, #1
        jr      fl_done
fl_ok:  xor     a, a
fl_done: ld      (_fa_rc), a
        ld      a, #0xF0
        ld      (0x4000), a     ; reset: read mode
        ldh     a, (HB_ROM)     ; the caller's bank again
        ld      (MBC_ROMBANK), a
        ret
fl_erase:
        ld      a, (_fa_bank)
        ld      (MBC_ROMBANK), a
        ld      a, #0xAA
        ld      (0x4AAA), a
        ld      a, #0x55
        ld      (0x4555), a
        ld      a, #0x80
        ld      (0x4AAA), a
        ld      a, #0xAA
        ld      (0x4AAA), a
        ld      a, #0x55
        ld      (0x4555), a
        ld      a, #0x30
        ld      (0x4000), a     ; the sector (the bank selects it)
        ld      de, #0
        ld      b, #40
fl_ew:  ld      a, (0x4000)
        and     a, #0x80
        jr      NZ, fl_ok
        dec     de
        ld      a, d
        or      a, e
        jr      NZ, fl_ew
        dec     b
        jr      NZ, fl_ew
        jr      fl_fail         ; the chip did not say done in time
fl_end:
