;===================================================================
; hi.s - the screen, keyboard and disk code of the Amstrad PCW8256 port, assembled for 0xF000 (loaded there by
; boot.s, never touched by the kernel), and its font, assembled for 0xA000 in bank 5.
;
; The kernel runs with banks 0,1,2,7 at 0000,4000,8000,C000 (ports F0-F3 = 0x80 + bank).  The screen is in banks 4 and
; 5, which "the screen map" (banks 0,4,5,7) puts at 0x4000-0xBFFF, so everything that runs while the screen is mapped
; lives up here: interrupts off, a private stack, switch, draw, switch back.
;   Screen: 720 x 256, one bit a pixel, 90 x 32 cells of 8x8.  The video reads each scan line through the roller RAM
;   (a table of 256 line addresses, here in bank 6 at 0x18000, port F5 = 0xC0); the 90 bytes of a line are 8 apart, so
;   with line l of text row r at 0x10000 + r * 720 + l a cell is 8 consecutive bytes: cell (r, c) = 0x4000 + r * 720 +
;   c * 8 in the screen map.  Port F6 picks the table entry shown on the top line: scrolling is F6 += 8 and clearing
;   the new bottom row.  HI_TOP is the text row shown at the top.
;   F000 draw     (HI_C) char at row HI_ROW, column HI_COL           F003 clrrow  row HI_ROW
;   F006 scroll   rows 1-31 up one, row 31 cleared                    F009 cursor  XOR the cell at HI_ROW, HI_COL
;   F00C init     roller RAM, video on, clear the bitmap and the text shadow
;   F00F disk     read / write one 512B sector with the uPD765 (D_TRK, D_ID, D_OP, D_BUF -> D_RES), as arch/z80-amstradcpc
;   F012 kbread   the 11 keyboard lines (bank 3, 0x3FF0-0x3FFA, written there by the keyboard controller) to KBM
; The text shadow (90 x 32 characters at 0xF400) is kept so that tests can read the screen as text.
;   F3F0 HI_C, F3F1 HI_ROW, F3F2 HI_COL, F3F3 HI_TOP, F3F4 saved SP; F3E0-F3E7 the disk variables; F3C0-F3CA KBM
;   F290-F30F the console's key queue (console.c, 128 bytes): hi.s's code must end below it (hi_end)
;   FF40 keyboard tables (console.c reads them); A000 (screen map) font, 96 x 8 bytes
;===================================================================
HI_C    = 0xF3F0
HI_ROW  = 0xF3F1
HI_COL  = 0xF3F2
HI_TOP  = 0xF3F3
SPSAVE  = 0xF3F4
D_TRK   = 0xF3E0                ; disk: track, sector id (0x41-0x49), op (0 read, 1 write), buffer, head track + 1 (0 = unknown), result
D_ID    = 0xF3E1
D_OP    = 0xF3E2
D_BUF   = 0xF3E3
D_CYL   = 0xF3E5
D_RES   = 0xF3E6
D_TRY   = 0xF3E7
KBM     = 0xF3C0                ; 11 bytes, 1 = pressed (our keyboard controller sends them inverted)
STK     = 0xF3C0                ; the private stack grows down from here
SHADOW  = 0xF400
COLS    = 90
ROWS    = 32
SCR     = 0x4000                ; the screen (banks 4, 5) in the screen map
FONT    = 0xA000                ; bank 5 + 0x2000, in the screen map

        .module hi
        .area   _HI (ABS)
        .org    0xF000
        jp      draw
        jp      clrrow
        jp      scroll
        jp      cursor
        jp      init
        jp      disk
        jp      kbread

; enter: interrupts off, private stack, the screen map.  Leaves IFF2 on the stack.
enter:
        pop     hl                      ; return address
        ld      a, i
        push    af
        di
        ld      (SPSAVE), sp
        ld      sp, #STK
        push    hl
        ld      a, #0x84
        out     (0xF1), a
        inc     a
        out     (0xF2), a
        ret

; leave: the kernel map again, the caller's stack, interrupts as they were
leave:
        ld      a, #0x81
        out     (0xF1), a
        inc     a
        out     (0xF2), a
        ld      sp, (SPSAVE)
        pop     af
        ret     po
        ei
        ret

; a = text row -> hl = bitmap address of its first cell (row HI_TOP + a, mod 32, times 720)
rowaddr:
        ld      hl, #HI_TOP
        add     a, (hl)
        and     a, #ROWS - 1
        ld      l, a
        ld      h, #0
        add     hl, hl
        add     hl, hl
        add     hl, hl
        add     hl, hl                  ; 16
        ld      d, h
        ld      e, l
        add     hl, hl
        add     hl, hl                  ; 64
        push    hl
        add     hl, hl                  ; 128
        push    hl
        add     hl, hl
        add     hl, hl                  ; 512
        pop     bc
        add     hl, bc
        pop     bc
        add     hl, bc
        add     hl, de                  ; 720
        ld      de, #SCR
        add     hl, de
        ret

; a = text row -> hl = shadow address of its first cell (a * 90)
shaddr:
        ld      l, a
        ld      h, #0
        add     hl, hl                  ; 2
        ld      d, h
        ld      e, l
        add     hl, hl
        add     hl, hl                  ; 8
        push    hl
        add     hl, hl                  ; 16
        push    hl
        add     hl, hl
        add     hl, hl                  ; 64
        pop     bc
        add     hl, bc
        pop     bc
        add     hl, bc
        add     hl, de                  ; 90
        ld      de, #SHADOW
        add     hl, de
        ret

; cell address in de (bitmap) for HI_ROW, HI_COL
cell:
        ld      a, (HI_ROW)
        call    rowaddr
        ld      a, (HI_COL)
        ld      e, a
        ld      d, #0
        ex      de, hl
        add     hl, hl
        add     hl, hl
        add     hl, hl
        add     hl, de
        ex      de, hl
        ret

draw:
        call    enter
        call    cell
        ld      a, (HI_C)
        sub     a, #0x20
        cp      a, #96
        jr      c, 1$
        xor     a, a
1$:     ld      l, a
        ld      h, #0
        add     hl, hl
        add     hl, hl
        add     hl, hl
        ld      bc, #FONT
        add     hl, bc
        ld      bc, #8
        ldir
        ; shadow
        ld      a, (HI_ROW)
        call    shaddr
        ld      a, (HI_COL)
        ld      e, a
        ld      d, #0
        add     hl, de
        ld      a, (HI_C)
        ld      (hl), a
        jp      leave

cursor:
        call    enter
        call    cell
        ld      b, #8
1$:     ld      a, (de)
        cpl
        ld      (de), a
        inc     de
        djnz    1$
        jp      leave

clrrow:
        call    enter
        ld      a, (HI_ROW)
        call    clr1
        jp      leave

; clear text row a (bitmap and shadow)
clr1:
        push    af
        call    rowaddr
        ld      d, h
        ld      e, l
        inc     de
        ld      (hl), #0
        ld      bc, #COLS * 8 - 1
        ldir
        pop     af
        call    shaddr
        ld      d, h
        ld      e, l
        inc     de
        ld      (hl), #0x20
        ld      bc, #COLS - 1
        ldir
        ret

scroll:
        call    enter
        ld      a, (HI_TOP)
        inc     a
        and     a, #ROWS - 1
        ld      (HI_TOP), a
        add     a, a
        add     a, a
        add     a, a
        out     (0xF6), a               ; the table entry shown on the top line
        ld      hl, #SHADOW + COLS
        ld      de, #SHADOW
        ld      bc, #(ROWS - 1) * COLS
        ldir
        ld      a, #ROWS - 1
        call    clr1
        jp      leave

init:
        call    enter
        ; the roller RAM: entry l (bank 6 + 2l) = the line address of line l & 7 of text row l / 8: 0x10000 + r * 720 + l,
        ; coded as bank (b16-14) -> b15-13, address / 16 -> b12-3, line -> b2-0, i.e. 0x8000 + r * 360 + l
        ld      a, #0x86
        out     (0xF1), a               ; bank 6 at 0x4000 for now
        ld      hl, #0x4000
        ld      de, #0x8000
        ld      b, #ROWS
1$:     ld      c, #0
2$:     ld      a, e
        or      a, c
        ld      (hl), a
        inc     hl
        ld      (hl), d
        inc     hl
        inc     c
        ld      a, c
        cp      a, #8
        jr      nz, 2$
        ex      de, hl
        ld      a, b
        ld      bc, #360
        add     hl, bc
        ld      b, a
        ex      de, hl
        djnz    1$
        ld      a, #0x84
        out     (0xF1), a
        ld      a, #0xC0                ; roller RAM at bank 6 + 0
        out     (0xF5), a
        xor     a, a
        ld      (HI_TOP), a
        out     (0xF6), a
        ld      a, #0x40                ; video on, not inverted
        out     (0xF7), a
        ld      hl, #SCR
        ld      de, #SCR + 1
        ld      bc, #ROWS * COLS * 8 - 1
        ld      (hl), #0
        ldir                            ; bitmap
        ld      hl, #SHADOW
        ld      de, #SHADOW + 1
        ld      bc, #ROWS * COLS - 1
        ld      (hl), #0x20
        ldir
        jp      leave

; the keyboard lines: bank 3 at 0x4000 for a moment (its top 16 bytes read as the keyboard).  The caller's stack is not
; in block 1 (the kernel's is in 0x8000-0x8FFF, the processes' above 0x8000).
kbread:
        ld      a, i
        push    af
        di
        ld      a, #0x83
        out     (0xF1), a
        ld      hl, #0x7FF0
        ld      de, #KBM
        ld      bc, #11
        ldir
        ld      a, #0x81
        out     (0xF1), a
        pop     af
        ret     po
        ei
        ret

;---- uPD765: main status port 0x00, data port 0x01; motor on = system control (F8) 9 ----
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

; after a seek or a recalibrate: Sense Interrupt Status until it reports the seek end (an "invalid" 0x80 means nothing
; is pending yet: one result byte only)
sense:  ld      a, #0x08
        call    wr
        call    rd
        ld      e, a
        cp      a, #0x80
        jr      z, sense
        call    rd                      ; PCN
        ld      a, e
        and     a, #0x20
        jr      z, sense
        ret

disk:
        ld      a, #9                   ; motor on (stage 1 turned it on; it is never turned off)
        out     (0xF8), a
        ld      a, #3
        ld      (D_TRY), a
dtry:   ld      a, (D_CYL)
        or      a, a
        jr      nz, known
        ld      a, #0x07                ; recalibrate
        call    wr
        xor     a, a
        call    wr
        call    sense
        ld      a, #1
        ld      (D_CYL), a
known:  ld      a, (D_TRK)
        ld      b, a
        ld      a, (D_CYL)
        dec     a
        cp      a, b
        jr      z, seekd
        ld      a, #0x0F                ; seek
        call    wr
        xor     a, a
        call    wr
        ld      a, (D_TRK)
        call    wr
        call    sense
        ld      a, (D_TRK)
        inc     a
        ld      (D_CYL), a
seekd:  ld      a, (D_OP)
        or      a, a
        ld      a, #0x46                ; read data, MFM
        jr      z, 1$
        ld      a, #0x45                ; write data, MFM
1$:     call    wr
        xor     a, a                    ; head 0, drive 0
        call    wr
        ld      a, (D_TRK)
        call    wr
        xor     a, a
        call    wr
        ld      a, (D_ID)
        call    wr
        ld      a, #2                   ; 512 bytes
        call    wr
        ld      a, (D_ID)               ; end of track = this sector
        call    wr
        ld      a, #0x2A
        call    wr
        ld      a, #0xFF
        call    wr
        ld      hl, (D_BUF)
        ld      c, #0x01
        ld      a, (D_OP)
        or      a, a
        jr      nz, wrloop
rdloop: in      a, (0x00)
        or      a, a                    ; (in a,(n) sets no flags)
        jp      p, rdloop
        and     a, #0x20                ; still in the execution phase?
        jr      z, xdone
        ini
        jr      rdloop
wrloop: in      a, (0x00)
        or      a, a                    ; (in a,(n) sets no flags)
        jp      p, wrloop
        and     a, #0x20
        jr      z, xdone
        outi
        jr      wrloop
xdone:  call    rd                      ; ST0
        ld      e, a
        call    rd                      ; ST1
        ld      l, a
        ld      d, #5                   ; ST2 C H R N
2$:     call    rd
        dec     d
        jr      nz, 2$
        ; no terminal count is given: ending at the last sector gives "abnormal termination, end of cylinder"
        ld      a, e
        and     a, #0xC0
        jr      z, ok
        cp      a, #0x40
        jr      nz, bad
        ld      a, l
        cp      a, #0x80
        jr      z, ok
bad:    xor     a, a
        ld      (D_CYL), a              ; recalibrate on the next try
        ld      a, (D_TRY)
        dec     a
        ld      (D_TRY), a
        jp      nz, dtry
        ld      a, #1
        ld      (D_RES), a
        ret
ok:     xor     a, a
        ld      (D_RES), a
        ret
hi_end:

        .area   _HIKEYS (ABS)
        .org    0xFF40
        .include "keys.inc"

        .area   _HIFONT (ABS)
        .org    FONT
        .include "font.inc"
