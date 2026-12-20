;===================================================================
; exos.s - our stand-in system ROM for MAME's ep128 (not Enterprise's EXOS; tools/mkroms.py makes it into
; 9256ds-0019_enter08-45-a.u2).  At reset Dave maps ROM segment 0 at all four pages.  The code at 0 maps RAM segment FB
; at page 3, copies the loader (assembled for 0xE000, kept at ROM 0x0100) there and jumps to it.  The loader maps RAM
; segments F8-FA at pages 0-2, reads hi.s (HSECT sectors) to 0xF000 and the kernel (KSECT sectors) to 0x0100 from the
; EXDOS card's WD1770 (polled; again after an error) and jumps to 0x0100.
;   Physical sector p: cylinder p / 18, side p / 9 % 2, id p % 9 + 1.  The kernel is p = 2.., hi.s p = 66.. (mkdisk.py).
;===================================================================
KFIRST  = 2
KSECT   = 64
HFIRST  = KFIRST + KSECT
HSECT   = 8
LOADER  = 0xE000
LSIZE   = 0x0400

        .module exos
        .area   EXOS (ABS)
        .org    0x0000
        di
        ld      a, #0xFB                ; RAM at page 3
        out     (0xB3), a
        ld      sp, #LOADER
        ld      hl, #0x0100
        ld      de, #LOADER
        ld      bc, #LSIZE
        ldir
        jp      LOADER

        .area   LOADER (ABS)
        .org    LOADER
        ld      a, #0xF8                ; RAM at pages 0-2
        out     (0xB0), a
        inc     a
        out     (0xB1), a
        inc     a
        out     (0xB2), a
        xor     a, a
        out     (0x81), a               ; border black
        ld      a, #0x01                ; drive 0, side 0, double density
        out     (0x18), a
        xor     a, a                    ; restore (spin-up, 6ms steps)
        out     (0x10), a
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
        sub     a, #18
        jr      nc, 1$
        add     a, #18
        ld      b, #0x01                ; side 0
        cp      a, #9
        jr      c, 2$
        sub     a, #9
        ld      b, #0x11                ; side 1
2$:     inc     a
        ld      (sid), a
        ld      a, b
        out     (0x18), a
        in      a, (0x11)               ; seek when the track register differs
        cp      a, c
        jr      z, 3$
        ld      a, c
        out     (0x13), a
        ld      a, #0x10                ; seek, no verify
        out     (0x10), a
        call    fwait
3$:     ld      a, (sid)
        out     (0x12), a
        push    hl
        ld      a, #0x80                ; read sector
        out     (0x10), a
        call    delay
4$:     in      a, (0x10)
        rrca                            ; busy -> carry
        jr      nc, 5$
        rrca                            ; DRQ -> carry
        jr      nc, 4$
        in      a, (0x13)
        ld      (hl), a
        inc     hl
        jr      4$
5$:     in      a, (0x10)
        and     a, #0x1C                ; record not found, CRC, lost data
        jr      nz, 6$
        pop     af                      ; (the sector start)
        ret
6$:     pop     hl
        xor     a, a                    ; restore, then try again
        out     (0x10), a
        call    fwait
        jr      rsec

; the WD1770 needs a moment before its status shows a command
delay:  ld      b, #40
1$:     djnz    1$
        ret

fwait:  call    delay
1$:     in      a, (0x10)
        rrca
        jr      c, 1$
        ret

sid:    .db     0
