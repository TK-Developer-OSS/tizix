;===================================================================
; samrom.s - our stand-in ROM for MAME's samcoupe (not the SAM's ROM; tools/mkroms.py makes it into rom31.z5).  At reset
; ROM 0 is at 0x0000 (LMPR 0x0F) and HMPR = 1.  The code at 0 maps RAM pages 2-3 at 0x8000 (HMPR 2), copies the loader
; (assembled for 0xE000, kept at ROM 0x0100) there and jumps to it.  The loader maps RAM pages 0-1 at 0x0000 (LMPR
; 0x20, ROM 0 off), reads hi.s (HSECT sectors) to 0xF000 and the kernel (KSECT sectors) to 0x0100 from drive 1's
; WD1772 (polled; again after an error) and jumps to 0x0100.
;   Physical sector p: cylinder p / 20, side p / 10 % 2, id p % 10 + 1.  The kernel is p = 2.., hi.s p = 66.. (mkdisk.py).
;   The WD1772's registers are at 0xE0-0xE3 with side 0 selected, 0xE4-0xE7 with side 1 (address bit 2).
;===================================================================
KFIRST  = 2
KSECT   = 64
HFIRST  = KFIRST + KSECT
HSECT   = 8
LOADER  = 0xE000
LSIZE   = 0x0400

        .module samrom
        .area   SAMROM (ABS)
        .org    0x0000
        di
        ld      a, #0x02                ; RAM pages 2-3 at 0x8000
        out     (0xFB), a
        ld      sp, #LOADER
        ld      hl, #0x0100
        ld      de, #LOADER
        ld      bc, #LSIZE
        ldir
        jp      LOADER

        .area   LOADER (ABS)
        .org    LOADER
        ld      a, #0x20                ; RAM pages 0-1 at 0x0000, ROM 0 off
        out     (0xFA), a
        xor     a, a
        out     (0xFE), a               ; border black
        out     (0xE0), a               ; restore (spin-up, 6ms steps)
        call    fwait
        ld      hl, #0xF000
        ld      e, #HFIRST
        ld      b, #HSECT
        call    load
        ld      hl, #0x0100
        ld      e, #KFIRST
        ld      b, #KSECT
        call    load
        jp      0x0100

; b sectors from p = e to hl
load:   push    bc
        call    rsec
        inc     e
        pop     bc
        djnz    load
        ret

; sector p = e (under 256) to hl, hl advances; again until it reads cleanly
rsec:   ld      a, e
        ld      c, #0xFF
1$:     inc     c                       ; c = cylinder
        sub     a, #20
        jr      nc, 1$
        add     a, #20
        ld      b, #0xE0                ; side 0: the register base
        cp      a, #10
        jr      c, 2$
        sub     a, #10
        ld      b, #0xE4                ; side 1
2$:     inc     a
        ld      (sid), a
        ld      a, b
        ld      (base), a
        in      a, (0xE1)               ; seek when the track register differs
        cp      a, c
        jr      z, 3$
        ld      a, c
        out     (0xE3), a
        ld      a, #0x10                ; seek, no verify
        out     (0xE0), a
        call    fwait
3$:     ld      a, (sid)
        out     (0xE2), a
        push    hl
        ld      a, (base)
        ld      c, a
        ld      a, #0x80                ; read sector, on the side's registers
        out     (c), a
        call    delay
4$:     in      a, (c)
        rrca                            ; busy -> carry
        jr      nc, 5$
        rrca                            ; DRQ -> carry
        jr      nc, 4$
        inc     c
        inc     c
        inc     c
        ini
        dec     c
        dec     c
        dec     c
        jr      4$
5$:     in      a, (c)
        and     a, #0x1C                ; record not found, CRC, lost data
        jr      nz, 6$
        pop     af                      ; (the sector start)
        ret
6$:     pop     hl
        xor     a, a                    ; restore, then try again
        out     (0xE0), a
        call    fwait
        jr      rsec

; the WD1770 needs a moment before its status shows a command
delay:  ld      b, #40
1$:     djnz    1$
        ret

fwait:  call    delay
1$:     in      a, (0xE0)
        rrca
        jr      c, 1$
        ret

sid:    .db     0
base:   .db     0
