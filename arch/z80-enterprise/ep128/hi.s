;===================================================================
; hi.s - the screen code of the Enterprise 128 port, assembled for 0xF000 (loaded there by our system ROM, never
; touched by the kernel).
;
; The kernel runs with RAM segments F8-FB at pages 0-3 (Dave B0-B3).  The screen is video RAM segment FC (Nick address
; 0x0000) and the line parameter table (LPT) is segment FD (Nick 0x4000); "the screen map" puts them at 0x4000 and
; 0x8000, so everything that runs while they are mapped lives up here: interrupts off, a private stack, switch, draw,
; switch back.
;   Nick: 2-colour PIXEL mode, 40 slots of 16 pixels = 640 pixels a line, 80 bytes; the LPT has one block of 8 lines for
;   each text row, so row r's 8 lines are 640 consecutive bytes (line l at r * 640 + l * 80) and cell (r, c) line l is
;   at 0x4000 + r * 640 + l * 80 + c in the screen map.  Scrolling rewrites the 25 blocks' start addresses (HI_TOP is
;   the bitmap row shown at the top) and clears the new bottom row.
;   F000 draw     (HI_C) char at row HI_ROW, column HI_COL           F003 clrrow  row HI_ROW
;   F006 scroll   rows 1-24 up one, row 24 cleared                    F009 cursor  XOR the cell at HI_ROW, HI_COL
;   F00C init     the LPT, Nick's LPT pointer and border, clear the bitmap and the text shadow
; The text shadow (80 x 25 characters at 0xF400) is kept so that tests can read the screen as text.
;   F290-F30F the console's key queue (console.c, 128 bytes): hi.s's code must end below 0xF290
;   F3F0 HI_C, F3F1 HI_ROW, F3F2 HI_COL, F3F3 HI_TOP, F3F4 saved SP
;   FC00 font (96 x 8 bytes), FF00 keyboard tables (console.c reads them)
;===================================================================
HI_C    = 0xF3F0
HI_ROW  = 0xF3F1
HI_COL  = 0xF3F2
HI_TOP  = 0xF3F3
SPSAVE  = 0xF3F4
STK     = 0xF3E0                ; the private stack grows down from here
SHADOW  = 0xF400
FONT    = 0xFC00
COLS    = 80
ROWS    = 25
SCR     = 0x4000                ; the bitmap (segment FC) in the screen map
LPT     = 0x8000                ; the LPT (segment FD = Nick 0x4000) in the screen map
LPTN    = 0x4000                ; ... as Nick sees it
TEXT0   = LPT + 2 * 16          ; the first text row's block (after the sync and top border blocks)

        .module hi
        .area   _HI (ABS)
        .org    0xF000
        jp      draw
        jp      clrrow
        jp      scroll
        jp      cursor
        jp      init

; enter: interrupts off, private stack, the screen map.  Leaves IFF2 on the stack.
enter:
        pop     hl                      ; return address
        ld      a, i
        push    af
        di
        ld      (SPSAVE), sp
        ld      sp, #STK
        push    hl
        ld      a, #0xFC
        out     (0xB1), a
        inc     a
        out     (0xB2), a
        ret

; leave: the kernel map again, the caller's stack, interrupts as they were
leave:
        ld      a, #0xF9
        out     (0xB1), a
        inc     a
        out     (0xB2), a
        ld      sp, (SPSAVE)
        pop     af
        ret     po
        ei
        ret

; a = bitmap row -> hl = a * 640 (de is used)
mul640:
        ld      h, a
        ld      l, #0                   ; 256
        srl     h
        rr      l
        srl     h
        rr      l                       ; 64
        ld      d, h
        ld      e, l
        add     hl, hl
        add     hl, hl                  ; 256
        add     hl, de                  ; 320
        add     hl, hl                  ; 640
        ret

; a = text row -> a = its bitmap row ((HI_TOP + a) mod 25)
phys:
        ld      hl, #HI_TOP
        add     a, (hl)
        cp      a, #ROWS
        ret     c
        sub     a, #ROWS
        ret

; a = text row -> hl = bitmap address of its first line
rowaddr:
        call    phys
        call    mul640
        ld      de, #SCR
        add     hl, de
        ret

; a = text row -> hl = shadow address of its first cell (a * 80)
shaddr:
        ld      l, a
        ld      h, #0
        add     hl, hl
        add     hl, hl
        add     hl, hl
        add     hl, hl
        ld      d, h
        ld      e, l
        add     hl, hl
        add     hl, hl
        add     hl, de
        ld      de, #SHADOW
        add     hl, de
        ret

; hl += HI_COL
addcol:
        ld      a, (HI_COL)
        ld      e, a
        ld      d, #0
        add     hl, de
        ret

; cell address in hl (bitmap) for HI_ROW, HI_COL
cell:
        ld      a, (HI_ROW)
        call    rowaddr
        jr      addcol

draw:
        call    enter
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
        push    hl
        call    cell
        pop     de                      ; de = glyph, hl = cell
        ld      bc, #COLS
        ld      a, #8
2$:     ex      af, af'
        ld      a, (de)
        ld      (hl), a
        inc     de
        add     hl, bc
        ex      af, af'
        dec     a
        jr      nz, 2$
        ; shadow
        ld      a, (HI_ROW)
        call    shaddr
        call    addcol
        ld      a, (HI_C)
        ld      (hl), a
        jp      leave

cursor:
        call    enter
        call    cell
        ld      de, #COLS
        ld      b, #8
1$:     ld      a, (hl)
        cpl
        ld      (hl), a
        add     hl, de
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

; the 25 text blocks' start addresses (LD1, bytes 4-5 of a block) for HI_TOP
setld1:
        ld      ix, #TEXT0
        xor     a, a
1$:     push    af
        call    phys
        call    mul640                  ; Nick address of the bitmap row (segment FC = Nick 0x0000)
        ld      4(ix), l
        ld      5(ix), h
        ld      de, #16
        add     ix, de
        pop     af
        inc     a
        cp      a, #ROWS
        jr      nz, 1$
        ret

scroll:
        call    enter
        push    ix
        ld      a, (HI_TOP)
        inc     a
        cp      a, #ROWS
        jr      c, 1$
        xor     a, a
1$:     ld      (HI_TOP), a
        call    setld1
        ld      hl, #SHADOW + COLS
        ld      de, #SHADOW
        ld      bc, #(ROWS - 1) * COLS
        ldir
        ld      a, #ROWS - 1
        call    clr1
        pop     ix
        jp      leave

init:
        call    enter
        push    ix
        ; the LPT: sync (VIRQ: MAME starts its frame after it), top border, 25 text rows, bottom border (reload)
        ld      hl, #lptsrc
        ld      de, #LPT
        ld      bc, #2 * 16
        ldir
        ld      b, #ROWS
1$:     push    bc
        ld      hl, #lpttext
        ld      bc, #16
        ldir
        pop     bc
        djnz    1$
        ld      hl, #lptend
        ld      bc, #16
        ldir
        xor     a, a
        ld      (HI_TOP), a
        call    setld1
        xor     a, a
        out     (0x81), a               ; border black
        ld      a, #(LPTN >> 4) & 0xFF  ; LPT pointer (Nick address / 16): low, then high with the reload and
        out     (0x82), a               ; clock bits
        ld      a, #LPTN >> 12
        out     (0x83), a
        or      a, #0x40
        out     (0x83), a
        or      a, #0x80
        out     (0x83), a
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
        pop     ix
        jp      leave

; LPT blocks: SC (256 - lines), MB (b7 VIRQ, b6-5 colours, b4 VRES, b3-1 mode, b0 reload), LM, RM (slots), LD1, LD2,
; 8 palette entries.  Text: 2-colour PIXEL mode, VRES, slots 11-51 (640 pixels), pen 0 black, pen 1 white.
lptsrc:
        .db     256 - 3, 0x80, 11, 11, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0              ; sync (VSYNC mode), VIRQ
        .db     256 - 40, 0x02, 11, 11, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0             ; top border
lpttext:
        .db     256 - 8, 0x12, 11, 51, 0, 0, 0, 0, 0x00, 0xFF, 0, 0, 0, 0, 0, 0        ; a text row (LD1 by setld1)
lptend:
        .db     256 - 68, 0x03, 11, 11, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0             ; bottom border, reload

        .area   _HIFONT (ABS)
        .org    0xFC00
        .include "font.inc"

        .area   _HIKEYS (ABS)
        .org    0xFF00
        .include "keys.inc"
