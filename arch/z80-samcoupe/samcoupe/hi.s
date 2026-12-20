;===================================================================
; hi.s - the screen code of the SAM Coupe port, assembled for 0xF000 (loaded there by our stand-in ROM, never touched
; by the kernel).
;
; The kernel runs with RAM pages 0-3 (LMPR 0x20, HMPR 2).  The screen is pages 4-5 in mode 3 (VMPR 0x44: 512 x 192,
; 2 bits a pixel, 128 bytes a line, line y at y * 128); "the screen map" (LMPR 0x24) puts it at 0x0000-0x7FFF, so
; everything that runs while it is mapped lives up here: interrupts off, a private stack, switch, draw, switch back.
;   64 x 24 cells of 8x8: a glyph line is 2 bytes (each font bit -> 2 bits, through the table x2), cell (r, c) line l
;   at r * 1024 + l * 128 + c * 2.  Colour 0 black, colour 3 white (CLUT).  There is no hardware scroll: scroll copies.
;   F000 draw     (HI_C) char at row HI_ROW, column HI_COL           F003 clrrow  row HI_ROW
;   F006 scroll   rows 1-23 up one, row 23 cleared                    F009 cursor  XOR the cell at HI_ROW, HI_COL
;   F00C init     mode 3, colours, clear the bitmap and the text shadow
; The text shadow (64 x 24 characters at 0xF400) is kept so that tests can read the screen as text.
;   F290-F30F the console's key queue (console.c, 128 bytes): hi.s's code must end below 0xF290
;   F3F0 HI_C, F3F1 HI_ROW, F3F2 HI_COL, F3F4 saved SP
;   FC00 font (96 x 8 bytes), FF00 keyboard tables (console.c reads them)
;===================================================================
HI_C    = 0xF3F0
HI_ROW  = 0xF3F1
HI_COL  = 0xF3F2
SPSAVE  = 0xF3F4
STK     = 0xF3E0                ; the private stack grows down from here
SHADOW  = 0xF400
FONT    = 0xFC00
COLS    = 64
ROWS    = 24
SCR     = 0x0000                ; the screen (pages 4-5) in the screen map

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
        ld      a, #0x24                ; pages 4-5 at 0x0000, ROM 0 off
        out     (0xFA), a
        ret

; leave: the kernel map again, the caller's stack, interrupts as they were
leave:
        ld      a, #0x20
        out     (0xFA), a
        ld      sp, (SPSAVE)
        pop     af
        ret     po
        ei
        ret

; a = text row -> hl = bitmap address of its first line (a * 1024)
rowaddr:
        add     a, a
        add     a, a
        ld      h, a
        ld      l, #0
        ret

; a = text row -> hl = shadow address of its first cell (a * 64)
shaddr:
        ld      l, a
        ld      h, #0
        add     hl, hl
        add     hl, hl
        add     hl, hl
        add     hl, hl
        add     hl, hl
        add     hl, hl
        ld      de, #SHADOW
        add     hl, de
        ret

; cell address in hl (bitmap) for HI_ROW, HI_COL
cell:
        ld      a, (HI_ROW)
        call    rowaddr
        ld      a, (HI_COL)
        add     a, a
        ld      l, a
        ret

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
        ld      de, #FONT
        add     hl, de
        ex      de, hl                  ; de = glyph
        call    cell                    ; hl = cell
        ld      b, #8
2$:     push    bc
        ld      a, (de)
        inc     de
        ld      c, a
        rrca
        rrca
        rrca
        rrca
        and     a, #0x0F
        call    x2
        ld      (hl), a
        inc     hl
        ld      a, c
        and     a, #0x0F
        call    x2
        ld      (hl), a
        ld      bc, #128 - 1
        add     hl, bc
        pop     bc
        djnz    2$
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

; a = 4 pixels (b3 left) -> a = the same at 2 bits each (colour 3 or 0)
x2:     push    hl
        ld      hl, #x2tab
        add     a, l
        ld      l, a
        jr      nc, 1$
        inc     h
1$:     ld      a, (hl)
        pop     hl
        ret

x2tab:  .db     0x00, 0x03, 0x0C, 0x0F, 0x30, 0x33, 0x3C, 0x3F
        .db     0xC0, 0xC3, 0xCC, 0xCF, 0xF0, 0xF3, 0xFC, 0xFF

cursor:
        call    enter
        call    cell
        ld      de, #128 - 1
        ld      b, #8
1$:     ld      a, (hl)
        cpl
        ld      (hl), a
        inc     hl
        ld      a, (hl)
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
        ld      bc, #1024 - 1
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
        ld      hl, #SCR + 1024
        ld      de, #SCR
        ld      bc, #(ROWS - 1) * 1024
        ldir
        ld      hl, #SHADOW + COLS
        ld      de, #SHADOW
        ld      bc, #(ROWS - 1) * COLS
        ldir
        ld      a, #ROWS - 1
        call    clr1
        jp      leave

init:
        call    enter
        ld      bc, #0x00F8             ; CLUT 0 = black, 3 = bright white (CLUT index in the port's high byte)
        xor     a, a
        out     (c), a
        ld      b, #3
        ld      a, #0x7F
        out     (c), a
        xor     a, a
        out     (0xFE), a               ; border black
        ld      a, #0x44                ; mode 3, screen pages 4-5
        out     (0xFC), a
        ld      hl, #SCR
        ld      de, #SCR + 1
        ld      bc, #ROWS * 1024 - 1
        ld      (hl), #0
        ldir                            ; bitmap
        ld      hl, #SHADOW
        ld      de, #SHADOW + 1
        ld      bc, #ROWS * COLS - 1
        ld      (hl), #0x20
        ldir
        jp      leave

        .area   _HIFONT (ABS)
        .org    0xFC00
        .include "font.inc"

        .area   _HIKEYS (ABS)
        .org    0xFF00
        .include "keys.inc"
