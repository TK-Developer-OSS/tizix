;===================================================================
; boot.s - the Amstrad PCW8256 boot sector (track 0, sector id 0x41, 512 bytes; the disk layout of arch/z80-amstradcpc).
;
; Stage 1 (tools/stage1.s, in our stand-in printer controller ROM) reads it to 0x9000 and jumps there, with banks 0-3
; mapped and the drive motor on.  It reads, with the uPD765 (port 0x00 status, 0x01 data) polled, DSECT sectors of
; 512B (the font) to bank 5 + 0x2000 (through 0x6000, bank 5 mapped at 0x4000 for it), HSECT sectors to 0xF000 (hi.s,
; bank 7 mapped at 0xC000), then KSECT sectors to 0x0100 (the kernel), and jumps to 0x0100.
;   Physical sector p = track p / 9, id 0x41 + p % 9.  p = 0 is this sector; the FAT12 volume starts at p = 1, so the
;   kernel (FatFs sector 1 on, in the reserved sectors) is p = 2, hi.s p = 66, the font p = 74.
;===================================================================
KFIRST  = 2
KSECT   = 64
HFIRST  = KFIRST + KSECT
HSECT   = 8
DFIRST  = HFIRST + HSECT
DSECT   = 2
HERE    = 0x9000

        .module boot
        .area   _BOOT (ABS)
        .org    HERE
        di
        ld      sp, #HERE
        ld      a, #9                   ; motor on (stage 1 did it too)
        out     (0xF8), a
        ld      a, #0x85                ; bank 5 at 0x4000: the font goes to 0x6000 = bank 5 + 0x2000
        out     (0xF1), a
        ld      hl, #0x6000
        ld      de, #DFIRST / 9 * 256 + 0x41 + DFIRST % 9
        ld      a, #DSECT
        call    load
        ld      a, #0x81
        out     (0xF1), a
        ld      a, #0x87                ; bank 7 at 0xC000
        out     (0xF3), a
        ld      hl, #0xF000
        ld      de, #HFIRST / 9 * 256 + 0x41 + HFIRST % 9
        ld      a, #HSECT
        call    load
        ld      hl, #0x0100
        ld      de, #KFIRST / 9 * 256 + 0x41 + KFIRST % 9
        ld      a, #KSECT
        call    load
        jp      0x0100

; read a sectors to hl, from track d, sector id e, advancing
load:
        ld      (cnt), a
        ld      a, d
        ld      (trk), a
        ld      a, e
        ld      (sid), a
1$:     call    rsec
        ld      a, (sid)
        inc     a
        cp      a, #0x4A
        jr      c, 2$
        ld      a, #0x41
        ld      (sid), a
        ld      a, (trk)
        inc     a
        ld      (trk), a
        jr      3$
2$:     ld      (sid), a
3$:     ld      a, (cnt)
        dec     a
        ld      (cnt), a
        jr      nz, 1$
        ret

; read one sector to hl (hl advances by 512); again on an error, from a fresh seek
rsec:
        push    hl
        ld      a, (cyl)
        ld      b, a
        ld      a, (trk)
        cp      a, b
        jr      z, 2$
        ld      (cyl), a
        ld      a, #0x0F                ; seek
        call    wr
        xor     a, a
        call    wr
        ld      a, (trk)
        call    wr
1$:     ld      a, #0x08                ; sense interrupt status until the seek end
        call    wr
        call    rd
        ld      e, a
        cp      a, #0x80
        jr      z, 1$
        call    rd
        ld      a, e
        and     a, #0x20
        jr      z, 1$
2$:     ld      a, #0x46                ; read data, MFM
        call    wr
        xor     a, a                    ; head 0, drive 0
        call    wr
        ld      a, (trk)
        call    wr
        xor     a, a
        call    wr
        ld      a, (sid)
        call    wr
        ld      a, #2                   ; 512 bytes
        call    wr
        ld      a, (sid)                ; end of track = this sector
        call    wr
        ld      a, #0x2A
        call    wr
        ld      a, #0xFF
        call    wr
        ld      c, #0x01
3$:     in      a, (0x00)
        or      a, a                    ; (in a,(n) sets no flags)
        jp      p, 3$
        and     a, #0x20                ; execution phase over?
        jr      z, 4$
        ini
        jr      3$
4$:     call    rd                      ; result phase: ST0
        ld      d, a
        call    rd                      ; ST1
        ld      b, a
        ld      e, #5                   ; ST2 C H R N
5$:     call    rd
        dec     e
        jr      nz, 5$
        ld      a, d                    ; ok: normal end, or "abnormal, end of cylinder" (no terminal count is given)
        and     a, #0xC0
        jr      z, 6$
        cp      a, #0x40
        jr      nz, 7$
        ld      a, b
        cp      a, #0x80
        jr      z, 6$
7$:     ld      a, #0xFF                ; seek again
        ld      (cyl), a
        pop     hl
        jp      rsec
6$:     pop     de                      ; the sector start (hl is now past it)
        ret

wr:     push    af
1$:     in      a, (0x00)
        or      a, a                    ; (in a,(n) sets no flags)
        jp      p, 1$
        pop     af
        out     (0x01), a
        ret

rd:     in      a, (0x00)
        or      a, a                    ; (in a,(n) sets no flags)
        jp      p, rd
        in      a, (0x01)
        ret

trk:    .db     0
sid:    .db     0
cyl:    .db     0
cnt:    .db     0
